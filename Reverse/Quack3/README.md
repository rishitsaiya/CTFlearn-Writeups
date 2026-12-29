# Quack 3

- **Platform:** CTFlearn
- **Category:** Reverse Engineering
- **Flag:** `CTFlearn{qu4ck_qu4ck_h3r3_1s_th3_fl4g}`

## Challenge

We are given an archive containing three files:

| File | Purpose |
| --- | --- |
| `Dockerfile` | Builds the challenge image (tag `re_quack3`) and runs `./q3vm ./challenge.qvm` |
| `q3vm` | A stripped x86-64 ELF: the Quake 3 virtual machine interpreter |
| `challenge.q3vm` | The bytecode program the interpreter executes |

Running it just asks for a flag and rejects anything wrong:

```
$ ./q3vm ./challenge.q3vm
Loading vm file ./challenge.q3vm...
Input flag:
Nope!
```

Despite the "Quack" name this is not a stego challenge. The `re_` Docker tag and the `q3vm` binary make it a bytecode reversing task, so the goal is to understand what `challenge.q3vm` checks and recover the input that satisfies it.

## Recon

`challenge.q3vm` starts with the bytes `44 14 72 12`, which is the QVM magic `0x12721444`. The header is a standard `vmHeader_t`:

```
magic      = 0x12721444
insnCount  = 282
codeOffset = 32     codeLength = 872
dataOffset = 904    dataLength = 160
litLength  = 32     bssLength  = 65536
```

There is no off-the-shelf disassembler in the box, so I wrote a small one from the documented q3vm opcode table. Each instruction is a 1-byte opcode followed by a 4-byte operand (`ENTER`, `LEAVE`, `CONST`, `LOCAL`, the branch comparisons, `BLOCK_COPY`), a 1-byte operand (`ARG`), or no operand. The calling convention is the usual q3vm one: arguments land at `LOCAL(framesize + 8)`, `LOCAL(framesize + 12)`, and so on inside the callee, and negative `CALL` targets are host syscalls while positive targets are in-VM functions.

Disassembling the data section also gives the string table, which places the messages at VM addresses `160` (`Correct!`), `170` (`Nope!`), and `177` (`Input flag:`). The first 160 bytes of the data section hold a table of 32-bit integers starting at address `4`, plus a PRNG state word at address `156`.

## The check

The bytecode breaks down into a handful of helpers plus a main routine.

Helpers:

- `rng()` is a linear congruential generator. The seed at address `156` is initialised to `0xdeadbeef`, and each call does `seed = seed * 69069 + 1` and returns `seed & 0x7fff` (the low 15 bits).
- `rotl32(x, n)` and `rotr32(x, n)` are 32-bit bit rotations built from shifts and `BOR`.

Main routine:

1. Clear the 48-byte input buffer, print the prompt, and read the flag.
2. Loop `i` from `0` to `37` (38 bytes total, the flag length):
   - Take the input byte, sign-extend it, and replicate it: `t = c | (c << 8) | (c << 16)`, then `t = rotr32(t, 5)`.
   - Pull one PRNG value and rotate it: `r = rotl32(rng(), 5)`.
   - Update the table in place: `table[i] = table[i] - (r ^ t)`.
3. After the loop, the input is correct only if every `table[i] == 0`, i.e. for each position `table[i] == r_i ^ t_i`.

Because the LCG is fully deterministic (fixed seed, no input dependence) and the table is static, the whole thing inverts position by position.

## Solution

From `table[i] == r_i ^ t_i` and `t_i = rotr32(c_i | c_i<<8 | c_i<<16, 5)`:

```
t_i = table[i] ^ r_i
rotl32(t_i, 5) = c_i | (c_i << 8) | (c_i << 16)
c_i = rotl32(table[i] ^ r_i, 5) & 0xff        # the low byte is the original char
```

Replaying the LCG from `0xdeadbeef` and walking the 38 table entries recovers the flag directly. See [`solve.py`](./solve.py):

```
$ python3 solve.py
CTFlearn{qu4ck_qu4ck_h3r3_1s_th3_fl4g}
```

Verified against the real interpreter:

```
$ printf 'CTFlearn{qu4ck_qu4ck_h3r3_1s_th3_fl4g}' | ./q3vm ./challenge.q3vm
Loading vm file ./challenge.q3vm...
Input flag:
Correct!
```

## Flag

```
CTFlearn{qu4ck_qu4ck_h3r3_1s_th3_fl4g}
```
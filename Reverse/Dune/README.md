## Dune

The main idea is to recover the four arguments that `dune` checks before it prints the flag. The debug build gives us the function names, so we can follow each check separately and then try the same arguments on the stripped release build.

#### Step-1

We are given [`Dune.zip`](./Dune.zip). I extracted both Rust executables and used `nm -C` to find the functions that check the arguments.

```console
$ unzip -q Dune.zip target/debug/dune target/release/dune
$ nm -nC target/debug/dune | grep -E ' t dune::(check_arg[1-4]|arg3_test|test_arg4|get_arg4_data)$'
00000000000105e0 t dune::get_arg4_data
0000000000010730 t dune::test_arg4
0000000000010980 t dune::check_arg4
0000000000010c10 t dune::arg3_test
0000000000010dc0 t dune::check_arg3
0000000000010f00 t dune::check_arg2
0000000000011190 t dune::check_arg1
```

I followed the calls from `dune::main2`. The first three checks use the character position to select a comparison from a jump table. The fourth reads a vector of eleven 64-bit integers.

#### Step-2

I started with `check_arg1()`. It squares each character's value and compares the result with a constant. To see how to read those constants in the right order, I followed the first entry in the jump table.

```console
$ xxd -g1 -s 0x5b4dc -l 4 target/debug/dune
0005b4dc: c0 5d fb ff                                      .]..
$ xxd -g1 -s 0x1129c -l 8 target/debug/dune
0001129c: 81 7c 24 5c 00 19 00 00                          .|$\....
```

The first four bytes represent the signed little-endian offset `-0x4a240`. Adding it to the table address gives `0x5b4dc - 0x4a240 = 0x1129c`. The last four bytes of the `cmp` instruction there give us `0x1900 = 6400`. Its square root is `80`, the ASCII value of `P`.

The other two tables work the same way. Each comparison constant starts four bytes into the instruction. For this debug build, the addresses in `.text` and `.rodata` match their file offsets.

| Function | Table | What the function compares | Argument |
| --- | --- | --- | --- |
| `check_arg1` | `0x5b4dc` | Four character squares, `6400, 9409, 13689, 11664` | `Paul` |
| `check_arg2` | `0x5b4c0` | Seven bytes XORed with `0xaa + i`, starting at index 0 | `Arrak1s` |
| `arg3_test` | `0x5b49c` | Nine character cubes | `*Je55ica*` |

For the second argument, the first stored byte gives `0xeb ^ 0xaa = 0x41`, or `A`. For the third, the first and last constants are both `74088 = 42 ** 3`. Both asterisks are part of the argument.

#### Step-3

`get_arg4_data()` loads each 64-bit integer with a `movabs rsi, imm64` instruction. The first two bytes below are the opcode and the next eight hold the first integer.

```console
$ xxd -g1 -s 0x105fb -l 10 target/debug/dune
000105fb: 48 be ab fe 0c d6 97 6b 3c 00                    H......k<.
```

`test_arg4()` splits that integer into two 16-bit values and one 32-bit total. It checks whether `a * c + b * c == total`, where `c` is the character value. Factoring out `c` gives us the first character directly.

```text
a     = 0xfeab     = 65195
b     = 0xd60c     = 54796
total = 0x003c6b97 = 3959703
c     = 3959703 / (65195 + 54796) = 33 = '!'
```

All eleven divisions give exact integers. Reading the characters in order gives `!Duke_Let0?`. The character before the question mark is a zero.

#### Step-4

Once the arguments pass, `main2()` builds a byte array. It appends the squares from the first argument, the XOR results from the second, the cubes from the third and the character values from the fourth.

The detail that matters here is how `append_int_bytes32()` writes an integer. It takes the low byte, shifts right by eight bits and repeats until the value reaches zero. For instance, `6400` contributes just `00 19`. The four arguments contribute `8 + 7 + 27 + 11 = 53` bytes, and their sum is `5307`. Both numbers match the checks in `main2()`.

The program takes the SHA-256 digest of those 53 bytes. `get_flag()` XORs the 16 bytes from `get_encrypted_flag()` with the first 16 digest bytes. The first pair gives `0x8e ^ 0xa4 = 0x2a`, or `*`. The program wraps the resulting text in `CTFlearn{}`.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read the constants from the debug build and reproduce the program's output using the Python 3 standard library. It reads `target/debug/dune` if present and otherwise opens it directly from `Dune.zip`.

```python
#!/usr/bin/env python3
import re
import shlex
import struct
from hashlib import sha256
from math import isqrt
from pathlib import Path
from zipfile import ZipFile


def read_debug():
    folder = Path(__file__).resolve().parent
    path = folder / "target/debug/dune"
    if path.is_file():
        return path.read_bytes()
    with ZipFile(folder / "Dune.zip") as archive:
        return archive.read("target/debug/dune")


def comparisons(binary, table, count, fmt):
    # Each signed displacement is relative to the start of the jump table.
    offsets = struct.unpack_from(f"<{count}i", binary, table)
    # The immediate follows the first four bytes of each cmp instruction.
    return [struct.unpack_from(fmt, binary, table + offset + 4)[0] for offset in offsets]


def get_arguments(binary):
    squares = comparisons(binary, 0x5b4dc, 4, "<I")
    masked = comparisons(binary, 0x5b4c0, 7, "<B")
    cubes = comparisons(binary, 0x5b49c, 9, "<I")

    arg1 = bytes(isqrt(n) for n in squares)
    start = binary[0x10f27]  # Initial mask in check_arg2
    arg2 = bytes(n ^ (start + i) for i, n in enumerate(masked))
    cube_roots = {c ** 3: c for c in range(256)}
    arg3 = bytes(cube_roots[n] for n in cubes)

    # get_arg4_data loads each packed integer with movabs rsi, imm64.
    code = binary[0x105e0:0x10728]
    arg4 = bytearray()
    for raw in re.findall(rb"\x48\xbe(.{8})\xe8", code, re.DOTALL):
        a, b, total = struct.unpack("<HHI", raw)
        char, remainder = divmod(total, a + b)
        if remainder:
            raise ValueError("Unexpected fourth argument constant")
        arg4.append(char)

    return arg1, arg2, arg3, bytes(arg4)


def get_flag(binary, args):
    arg1, arg2, arg3, arg4 = args
    start = binary[0x10f27]
    values = [c ** 2 for c in arg1]
    values.extend(c ^ (start + i) for i, c in enumerate(arg2))
    values.extend(c ** 3 for c in arg3)
    values.extend(arg4)

    # append_int_bytes32 writes low bytes first and stops when the value is zero.
    data = b"".join(n.to_bytes((n.bit_length() + 7) // 8, "little") for n in values)
    if len(data) != 53 or sum(data) != 5307:
        raise ValueError("Argument bytes failed the checks in main2")

    # get_encrypted_flag pushes one byte per mov esi, imm32 and call rax.
    code = binary[0x10430:0x105da]
    stored = re.findall(rb"\xbe(.)\x00\x00\x00\xff\xd0", code, re.DOTALL)
    if len(stored) != 16:
        raise ValueError("Expected 16 flag bytes")
    digest = sha256(data).digest()
    text = bytes(b[0] ^ d for b, d in zip(stored, digest))
    return "CTFlearn{" + text.decode("ascii") + "}"


if __name__ == "__main__":
    binary = read_debug()
    args = get_arguments(binary)
    print("./target/debug/dune " + shlex.join(arg.decode("ascii") for arg in args))
    print("Flag: " + get_flag(binary, args))
```

#### Step-6

Running the script gives us the flag and the command for the debug build extracted in Step-1. The single quotes keep the shell from expanding the special characters in the last two arguments.

```console
$ python3 exploit.py
./target/debug/dune Paul Arrak1s '*Je55ica*' '!Duke_Let0?'
Flag: CTFlearn{**Duncan_1dah0**}
```

I ran both unmodified x86-64 executables under QEMU. Both accepted all four arguments and printed the same flag. On x86-64 Linux, we can run them directly from the challenge folder.

```console
$ ./target/debug/dune Paul Arrak1s '*Je55ica*' '!Duke_Let0?' | tail -2
You found the flag! -> 'CTFlearn{**Duncan_1dah0**}'
Congratulations you found the flag!
$ ./target/release/dune Paul Arrak1s '*Je55ica*' '!Duke_Let0?' | tail -2
You found the flag! -> 'CTFlearn{**Duncan_1dah0**}'
Congratulations you found the flag!
```
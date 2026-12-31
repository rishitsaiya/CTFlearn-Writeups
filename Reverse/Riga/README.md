## Riga

The main idea is to read the code that chooses and runs the flag check, recover the table it compares against, and invert the character transform, instead of running the program. Running it is a trap in two ways: every check guards itself with a timing test, and a global decides which of three checks runs, where two of them hold decoy flags.

#### Step-1

We are given [`Riga`](./Riga), a 64-bit Linux executable that is not stripped, so the function names are visible. The author's readme says the challenge has "two aspects" that make it harder than usual. The function names are food themed and `gettimeofday` is imported, which is the first hint.

```console
$ nm Riga | grep -E 'main|HerbalTea|BlackRyeBread|beerEmbassy|pickles'
00000000000010e0 T main
0000000000001480 T _Z10HerbalTea0Pc
0000000000001550 T _Z10HerbalTea1Pc
0000000000001610 T _Z10HerbalTea2Pc
0000000000001c50 T _Z13BlackRyeBreadv
0000000000004010 D beerEmbassy
0000000000004020 D pickles2
0000000000004040 D pickles1
0000000000004060 D pickles0
```

`main` takes our input as `argv[1]`, copies it into a buffer, and XORs every byte with `0xde`. It then reads the global `beerEmbassy` and calls one of three checks: `HerbalTea1` when it is `0`, `HerbalTea0` when it is `1`, and `HerbalTea2` otherwise.

```console
$ objdump -d -M intel --disassemble=main Riga | grep -E '1130:|1152:|115f:|1161:|1163:|1166:|1168:'
    1130:   xor    BYTE PTR [rbx],0xde
    1152:   mov    eax,DWORD PTR [rip+0x2eb8]        # 4010 <beerEmbassy>
    115f:   test   eax,eax
    1161:   je     118e <main+0xae>                  # beerEmbassy == 0 -> HerbalTea1
    1163:   sub    eax,0x1
    1166:   je     11a1 <main+0xc1>                  # beerEmbassy == 1 -> HerbalTea0
    1168:   call   1610 <_Z10HerbalTea2Pc>           # else            -> HerbalTea2
```

#### Step-2

Each validator starts by XORing the buffer with `0xde` a second time. Because `main` already XORed the input with `0xde`, the two cancel and the validator works on the original `argv[1]` bytes, so that XOR is only there to waste our time. The validator then enforces a length and compares a transform of each character against its own table. `HerbalTea0` wants `0x1e` (30) characters.

```console
$ objdump -d -M intel Riga | grep -E '14bb:|14c4:|14cd:|14dd:'
    14bb:   cmp    rax,0x1e
    14c4:   xor    DWORD PTR [rbx+0x18],0xdededede
    14cd:   movabs rax,0xdededededededede
    14dd:   lea    rsi,[rip+0x2b7c]        # 4060 <pickles0>
```

The transform is a Caesar rotation within the 95 printable characters `[0x20, 0x7e]`, followed by `XOR 0xcb`. The rotation is `+0x11` (17) for `HerbalTea0`; if the sum runs past `0x7e` it subtracts `0x5f`, and if it runs below `0x20` it adds `0x5f`.

```console
$ objdump -d -M intel Riga | grep -E '1519:|151c:|1520:|1528:|152b:|1500:|1503:'
    1519:   lea    eax,[rdx+0x11]                    # rotate by 17
    151c:   cmp    al,0x7e
    1500:   lea    eax,[rdx-0x4e]                    # wrap: -0x5f when past 0x7e
    1503:   xor    eax,0xffffffcb                    # XOR 0xcb
    1520:   add    edx,0x70                          # wrap: +0x5f when below 0x20
    1528:   xor    eax,0xffffffcb                    # XOR 0xcb
    152b:   cmp    al,BYTE PTR [rsi+rcx*1]           # compare against pickles0[i]
```

`HerbalTea1` and `HerbalTea2` are identical in shape with different lengths, rotations and tables.

| Validator | `beerEmbassy` | Table | Length | Rotation |
| --- | --- | --- | --- | --- |
| `HerbalTea1` | `0` | `pickles1` | 26 | 18 |
| `HerbalTea0` | `1` | `pickles0` | 30 | 17 |
| `HerbalTea2` | `>= 2` | `pickles2` | 24 | 19 |

#### Step-3

The two hard aspects are both here. The first is a timing check. `BlackRyeBread`, which runs just before the branch in `main`, and each validator, call `gettimeofday` and subtract the global `potato0` that is set at startup. If more than two seconds have passed the validators return false, and `BlackRyeBread` also increments `beerEmbassy`. Single-stepping in a debugger blows past the two second window, so the check fails and the selected validator shifts. The challenge is meant to be solved statically.

```console
$ objdump -d -M intel Riga | grep -E '1c5d:|1c6e:|1c75:|1c79:|1c7b:'
    1c5d:   call   10c0 <gettimeofday@plt>
    1c6e:   sub    rax,QWORD PTR [rip+0x258b]        # 4200 <potato0>
    1c75:   cmp    rax,0x2
    1c79:   jle    1c82 <_Z13BlackRyeBreadv+0x32>
    1c7b:   add    DWORD PTR [rip+0x238e],0x1        # 4010 <beerEmbassy>
```

The second aspect is the choice of validator. `beerEmbassy` is initialised to `1` in `.data`, so in a normal fast run (where `BlackRyeBread` does not increment it) the program calls `HerbalTea0`. Grabbing the most obvious or last-defined validator leads to a decoy flag.

```console
$ readelf -x .data Riga | sed -n '/0x00004010/p'
  0x00004010 01000000 00000000 00000000 00000000 ................
```

#### Step-4

I recovered `pickles0` from `.data` and inverted the transform. The table is at virtual address `0x4060`, and `.data` is loaded from file offset `0x3000`, so the file offset is `0x3000 + (0x4060 - 0x4000) = 0x3060`.

```console
$ readelf -SW Riga | grep ' .data '
  [25] .data             PROGBITS        0000000000004000 003000 0000d7 00  WA  0   0 32
$ xxd -g1 -s 0x3060 -l 30 Riga
00003060: 9f ae 9c b6 bd b9 ef eb e6 9e b9 ec b3 b9 e3 b9  ................
00003070: bb a8 89 e3 bd ef bb 96 b9 ed e3 89 b9 e4        ..............
```

To invert one byte, undo the `XOR 0xcb` to get the rotated value, then rotate back by the same amount within `[0x20, 0x7e]`: `d = ((stored XOR 0xcb) - 0x20 - rot) mod 0x5f + 0x20`. The first three bytes recover the flag prefix.

```text
0x9f -> (0x9f ^ 0xcb) = 0x54, (0x54 - 0x20 - 17) mod 0x5f + 0x20 = 0x43 = 'C'
0xae -> (0xae ^ 0xcb) = 0x65, (0x65 - 0x20 - 17) mod 0x5f + 0x20 = 0x54 = 'T'
0x9c -> (0x9c ^ 0xcb) = 0x57, (0x57 - 0x20 - 17) mod 0x5f + 0x20 = 0x46 = 'F'
```

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read `beerEmbassy` and the chosen table from the binary and invert the transform using the Python 3 standard library. The script reads the file without executing or modifying it.

```python
#!/usr/bin/env python3
import struct
from pathlib import Path

# .data starts at virtual address 0x4000 and file offset 0x3000.
DATA_VADDR = 0x4000
DATA_OFFSET = 0x3000

# beerEmbassy (0x4010) selects the validator. It is initialised to 1 and a normal
# run leaves it there, so HerbalTea0 is the live check. Each validator rotates a
# character within the 95 printable codes [0x20, 0x7e] and then XORs with 0xcb.
#   beerEmbassy 0 -> HerbalTea1 / pickles1 (0x4040), 26 chars, rotate 18
#   beerEmbassy 1 -> HerbalTea0 / pickles0 (0x4060), 30 chars, rotate 17
#   beerEmbassy 2 -> HerbalTea2 / pickles2 (0x4020), 24 chars, rotate 19
VALIDATORS = {
    0: (0x4040, 26, 18),
    1: (0x4060, 30, 17),
    2: (0x4020, 24, 19),
}


def file_offset(vaddr):
    return DATA_OFFSET + (vaddr - DATA_VADDR)


def get_target(binary):
    # beerEmbassy is the 32-bit value at 0x4010.
    selector = struct.unpack_from("<I", binary, file_offset(0x4010))[0]
    vaddr, length, rotate = VALIDATORS.get(selector, VALIDATORS[2])
    offset = file_offset(vaddr)
    return binary[offset:offset + length], rotate


def solve(target):
    table, rotate = target

    # Reproduce the rotation + XOR 0xcb for every printable byte, then invert it.
    lookup = {}
    for c in range(0x20, 0x7f):
        rotated = (c - 0x20 + rotate) % 0x5f + 0x20
        lookup[rotated ^ 0xcb] = chr(c)

    return "".join(lookup[value] for value in table)


if __name__ == "__main__":
    binary = Path(__file__).with_name("Riga").read_bytes()
    print("Flag: " + solve(get_target(binary)))
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{Daugava_R1ver_Latv1a}
```

The author ships the challenge sources encrypted with the flag as the password, so a clean decryption is an independent check. Only the real flag decrypts them; the two decoys fail with a padding error.

```console
$ openssl enc -d -aes-256-cbc -pbkdf2 -in sources.zip.enc -out sources.zip -k 'CTFlearn{Daugava_R1ver_Latv1a}'
$ file sources.zip
sources.zip: Zip archive data, at least v2.0 to extract
```

We can also run the binary directly, as long as we do not pause it and trip the timing check.

```console
$ ./Riga 'CTFlearn{Daugava_R1ver_Latv1a}'
Welcome to the CTFLearn.com Riga Reversing Challenge!
Congratulations!! You found the flag CTFlearn{Daugava_R1ver_Latv1a}
```

The other two strings the tables decode to, `CTFlearn{I_am_super_smart}` and `CTFlearn{I_Love_Latvia!}`, are decoys for the validators that only run on a slowed or perturbed path.
## Regina

The main idea is to follow the jump table and work backwards from the last flag check. That check tells us where the input ends, which gives us the length we need to recover the first 16 characters.

#### Step-1

We are given [`Regina.zip`](./Regina.zip). The readme calls the text inside `CTFlearn{}` the kernel. We pass only the kernel to the executable.

```console
$ unzip -q Regina.zip Regina
$ nm -n Regina | grep -E ' (_MainLoop|Label027|falseflag|flagtest|buffer1|w0|y0|z0|s3)$'
000000000040102d T _MainLoop
0000000000401133 T Label027
0000000000402091 d falseflag
000000000040216c d flagtest
00000000004021f8 b buffer1
00000000004022e0 b w0
0000000000402330 b y0
0000000000402380 b z0
00000000004023d0 b s3
```

I found two promising strings in the executable. The symbol at `0x402091` identifies `CTFlearn{O_Canada_Saskatchewan_I_L0ve_Y0u!}` as `falseflag`. The other string, `O_Canada_We_Stand_On_Guard_For_Thee!`, is labelled `flagtest`. To see which path actually checks our input, I started at `_MainLoop`.

#### Step-2

The entire loop is only seven bytes long. The `.text` section starts at address `0x401000` and file offset `0x1000`, so I subtracted `0x400000` from the address of `_MainLoop` to find it in the file.

```console
$ readelf -SW Regina | grep ' .text '
  [ 1] .text             PROGBITS        0000000000401000 001000 000971 00  AX  0   0 16
$ xxd -g1 -s 0x102d -l 7 Regina
0000102d: 50 0f 31 49 89 c6 c3                             P.1I...
```

Those seven bytes disassemble to four instructions.

```asm
push rax
rdtsc
mov r14, rax
ret
```

The trick is the first instruction. The program pushes the next code address onto the stack before `rdtsc` overwrites `rax`. The `ret` then takes that saved address from the stack and continues there.

The first destination is `Label027`. It fills `buffer1` with 25 code addresses. Many blocks load one of these addresses into `rax` and return to `_MainLoop`. I followed those loads to put the checks in execution order.

| Labels | What happens |
| --- | --- |
| `Label128`, `Label256` | Save the kernel address in `r8`, keep its length in `r9` and print the supplied text inside `CTFlearn{}`. |
| `Label304`, `Label405` | Check bytes 0 through 7 using the kernel length. |
| `Label282`, `Label133` | Check bytes 8 through 15 using an increasing sequence starting at the kernel length. |
| `Label056` | Check bytes 16 through 23 by swapping the two halves of each byte. |
| `Label012` | Check four bytes starting at offset 23, including the terminating null byte. |

#### Step-3

I started with `Label012` because it checks the end of the kernel without using its length. It reads four bytes from `[r8 + 0x17]`, XORs them with `0xbaadf00d` and compares the result with `s3`.

The initial value of `s3` is `0xaabbccdd`. Following the jump table revealed that `Label056d` overwrites it just before the comparison.

```console
$ xxd -g1 -s 0x15d0 -l 11 Regina
000015d0: c7 04 25 d0 23 40 00 79 82 d4 ba                 ..%.#@.y...
$ xxd -g1 -s 0x10fd -l 10 Regina
000010fd: 41 8b 58 17 81 f3 0d f0 ad ba                    A.X.......
```

The last four bytes of each line give us the two constants in little-endian order. Applying the XOR again gives us the original four bytes.

```text
0xbad48279 ^ 0xbaadf00d = 0x00797274

Offset       23   24   25   26
Hex          74   72   79   00
Character     t    r    y   NUL
```

The null byte is at offset 26, so the kernel has 26 characters. The `t` at offset 23 also belongs to the preceding eight-byte block. We only need to append `ry` after that block.

#### Step-4

I went back to `Label027` to find the values used in the other three checks. It initializes three groups of ten 64-bit integers, `w0` through `w9`, `y0` through `y9` and `z0` through `z9`.

```console
$ xxd -g1 -c18 -s 0x1289 -l 36 Regina
00001289: 48 b8 da 2b 97 40 dc 44 6e 7d 48 89 04 25 e0 22 40 00  H..+.@.Dn}H..%."@.
0000129b: 48 b8 41 e6 68 8d 87 33 7d 06 48 89 04 25 e8 22 40 00  H.A.h..3}.H..%."@.
```

Each line contains an 18-byte pair of instructions. The first loads an eight-byte value into `rax` after the two-byte opcode `48 b8`. The second stores it in memory. This is why the script uses the format `<2xQ8x` to read one unsigned integer per pair.

Three values change before the program uses them. I followed the writes to `w7`, `y8` and `z9` to get the values that reach the comparisons.

| Target | Value at the comparison | How to recover the input | Text |
| --- | --- | --- | --- |
| `w7` | `w3 ^ w5` | Read the bytes in big-endian order to account for `bswap`, then XOR each byte with 26. | `Sa5ka7ch` |
| `y8` | `y2 ^ y4` | Read the bytes in little-endian order and XOR them with 26 through 33 respectively. | `ewan_Whe` |
| `z9` | `z1 ^ z2` | Read the bytes in little-endian order and swap the high and low four bits of each byte. | `at_Count` |

For example, `w3 ^ w5` gives `0x497b2f717b2d7972`. The first byte after accounting for `bswap` is `0x49`. Since the length is `0x1a`, we get `0x49 ^ 0x1a = 0x53`, which is `S`. The last block ends in `t`, matching the overlap we found in Step-3.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to recover the kernel using the Python 3 standard library. It reads the extracted `Regina` executable if present and otherwise reads it directly from `Regina.zip`.

```python
#!/usr/bin/env python3
import struct
from pathlib import Path
from zipfile import ZipFile


def read_binary():
    folder = Path(__file__).resolve().parent
    path = folder / "Regina"
    if path.is_file():
        return path.read_bytes()
    with ZipFile(folder / "Regina.zip") as archive:
        return archive.read("Regina")


def get_constants(binary):
    # Each pair in Label027 has a 2-byte opcode, an 8-byte value and an 8-byte store.
    code = binary[0x1289:0x14a5]
    values = [n for (n,) in struct.iter_unpack("<2xQ8x", code)]
    if len(values) != 30:
        raise ValueError("Expected 30 constants in Label027")
    return values[:10], values[10:20], values[20:]


def solve(binary):
    w, y, z = get_constants(binary)

    # Label056d replaces s3 just before Label012 checks four bytes at offset 23.
    s3 = struct.unpack_from("<I", binary, 0x15d7)[0]
    mask = struct.unpack_from("<I", binary, 0x1103)[0]
    tail = struct.pack("<I", s3 ^ mask)
    if tail[-1] != 0:
        raise ValueError("Missing null terminator")
    length = 23 + tail.index(0)

    # Label405 reverses the byte order of the first block with bswap.
    w7 = (w[3] ^ w[5]).to_bytes(8, "big")
    first = bytes(b ^ length for b in w7)

    # Label282 increments the mask by one for each byte checked in Label133.
    y8 = (y[2] ^ y[4]).to_bytes(8, "little")
    second = bytes(b ^ (length + i) for i, b in enumerate(y8))

    # Label056 swaps the two four-bit halves of each byte.
    z9 = (z[1] ^ z[2]).to_bytes(8, "little")
    third = bytes(((b & 0xf) << 4) | (b >> 4) for b in z9)

    # Offset 23 belongs to both the third block and the tail.
    if third[-1] != tail[0]:
        raise ValueError("The last two checks disagree")
    return (first + second + third + tail[1:-1]).decode("ascii")


if __name__ == "__main__":
    kernel = solve(read_binary())
    print("Flag: CTFlearn{" + kernel + "}")
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{Sa5ka7chewan_Wheat_Country}
```

I verified the kernel against the original executable under QEMU. On x86-64 Linux, we can run it directly.

```console
$ ./Regina 'Sa5ka7chewan_Wheat_Country'
Hello CTFlearn.com Regina Reversing Challenge by kcbowhunter
Your flag is: CTFlearn{Sa5ka7chewan_Wheat_Country}
Congrats, you found the flag!!
All Done!
```

The program prints `Your flag is` before checking the input, and even a failed check exits with status 0. I confirmed the success message comes from `Label012` and changed one character in each of the four checked regions in separate runs. All four changes produced `Bad flag bruh!`.
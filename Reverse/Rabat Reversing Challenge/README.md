## Rabat Reversing Challenge

The main idea is to follow the first two eight-byte blocks of the input through the assembly. One routine checks their product and another checks their sum. Together these give us all 16 characters without brute force.

#### Step-1

We are given [`Rabat.zip`](./Rabat.zip). The readme calls the text inside `CTFlearn{}` the kernel. We pass just that text to the executable as its first argument.

```console
$ unzip -q Rabat.zip Rabat
$ nm -n Rabat | grep -E ' (_Banana|_Coconut|_DragonFruit|_Elderberry|_HoneydewMelon|_Guava|_Jackfruit|_Sum8Bytes|falseflag)$'
00000000004010a8 t _Banana
000000000040112e t _Coconut
00000000004011a0 t _DragonFruit
000000000040120a t _Elderberry
000000000040129c t _HoneydewMelon
0000000000401328 t _Guava
0000000000401378 t _Jackfruit
000000000040145f T _Sum8Bytes
00000000004020b9 d falseflag
```

The string `CTFlearn{Rabat_M0r0cc0!}` looks promising until we see that its address, `0x4020b9`, has the label `falseflag`. I followed the argument from `_Apple`, where the program saves its address in `r8`.

#### Step-2

`_Banana` loads the first eight bytes from `[r8]` into `rax` and the next eight from `[r8 + 8]` into `rbx`, then saves copies in `x0` and `x1`. At the end of the block I found a `ret` even though the program still had to check the input.

```console
$ readelf -SW Rabat | grep ' .text '
  [ 1] .text             PROGBITS        0000000000401000 001000 000496 00  AX  0   0 16
$ xxd -g1 -s 0x1128 -l 6 Rabat
00001128: 68 2e 11 40 00 c3                                h..@..
```

The address of `.text` is `0x400000` higher than its file offset. At address `0x401128`, the bytes above give us `push 0x40112e` followed by `ret`. The return instruction takes the address we just pushed and continues at `_Coconut`. Several other blocks use the same trick.

`_Coconut` executes `mul rbx`. If we call the first two unsigned little-endian numbers `x` and `y`, their 128-bit product ends up in `rdx:rax`. The code saves the low half in `rcx` and checks both halves against constants.

```console
$ xxd -g1 -s 0x1134 -l 10 Rabat
00001134: 48 b8 10 1f 0f 8f 47 9a 66 a1                    H.....G.f.
$ xxd -g1 -s 0x1169 -l 10 Rabat
00001169: 48 b8 00 d6 88 f8 f9 24 90 23                    H......$.#
```

Each `48 b8` is followed by an eight-byte constant. Reading them in little-endian order gives us the full product.

```text
low  = 0xa1669a478f0f1f10
high = 0x239024f9f888d600
P    = (high << 64) | low
     = 47271420571576975187315614910155530000
```

#### Step-3

The useful clue comes just after these comparisons. The program stores the addresses of `x0` and `x1` in `y0` and `y1`. I followed those pointers to `_Guava`. With the symbol names filled in, the instructions starting at `0x40134e` read as follows.

```asm
mov rbx, [y0]
mov rcx, [y1]
mov rbx, [rbx]
mov rcx, [rcx]
add rbx, rcx
cmp rax, rbx
```

The first two loads read the addresses. The next two read the original numbers. The program adds them and compares the sum with the constant it loaded into `rax` just before this sequence.

```console
$ xxd -g1 -s 0x1344 -l 10 Rabat
00001344: 48 b8 5b c2 c9 c5 aa cf d4 be                    H.[.......
```

This gives us `S = x + y = 0xbed4cfaac5c9c25b`. Both numbers consist of printable ASCII bytes, so the sum fits in 64 bits. We already know `P = x * y`. Substituting `y = S - x` gives us a quadratic equation.

```text
x * (S - x) = P
x² - Sx + P = 0

difference = isqrt(S² - 4P)
x = (S - difference) / 2
y = (S + difference) / 2
```

I used `math.isqrt()` to keep the calculation exact. Swapping the roots leaves the sum and product unchanged, so we still need to decide which block comes first. `_DragonFruit` calls `_Sum8Bytes` on each block and checks for 672 followed by 790.

| Unsigned value | Little-endian text | Byte sum |
| --- | --- | --- |
| `6872895664760900907` | `+Med1na_` | 672 |
| `6877948229877790000` | `0udayas_` | 790 |

The leading `+` is part of the first block. The second starts with the digit zero.

#### Step-4

`_Elderberry` divides the eight-byte integer at `[r8 + 16]` by the four-byte integer at `[r8 + 24]`. It compares the quotient in `rax` with `6388331258` and the remainder in `rdx` with `132013198`. I read these constants at file offsets `0x121f` and `0x1237`. The null byte check at `[r8 + 28]` gives us the kernel length.

I found the divisor in `_HoneydewMelon`. The instruction at `0x40130b` loads a constant into `eax` for a direct comparison with the last four bytes.

```console
$ xxd -g1 -s 0x130b -l 5 Rabat
0000130b: b8 61 62 61 37                                   .aba7
```

The four bytes after `b8` spell `aba7`. As a little-endian integer, that is `929129057`. Now we can reconstruct the dividend.

```text
dividend = quotient * divisor + remainder
         = 6388331258 * 929129057 + 132013198
         = 5935584197681176904
```

Writing the dividend as eight little-endian bytes gives us `Ha55an_R`. The byte sums of `Ha55an_R` and `aba7` are 659 and 347, matching both remaining checks.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read the constants from the executable and reconstruct all four blocks using the Python 3 standard library. It reads the extracted `Rabat` file if present and otherwise reads it directly from `Rabat.zip`.

```python
#!/usr/bin/env python3
import struct
from math import isqrt
from pathlib import Path
from zipfile import ZipFile


def read_binary():
    folder = Path(__file__).resolve().parent
    path = folder / "Rabat"
    if path.is_file():
        return path.read_bytes()
    with ZipFile(folder / "Rabat.zip") as archive:
        return archive.read("Rabat")


def solve(binary):
    def u64(offset):
        return struct.unpack_from("<Q", binary, offset)[0]

    def u32(offset):
        return struct.unpack_from("<I", binary, offset)[0]

    # _Coconut checks both halves of the product. _Guava checks the sum.
    product = (u64(0x116b) << 64) | u64(0x1136)
    total = u64(0x1346)
    difference = isqrt(total * total - 4 * product)
    x = (total - difference) // 2
    y = (total + difference) // 2
    if x * y != product or x + y != total:
        raise ValueError("The first two blocks failed the arithmetic checks")

    # _DragonFruit uses the byte sums to distinguish the two blocks.
    first, second = struct.pack("<Q", x), struct.pack("<Q", y)
    if sum(first) != u32(0x11cb):
        first, second = second, first

    # _Elderberry gives the quotient and remainder. _HoneydewMelon gives the divisor.
    quotient = u64(0x121f)
    remainder = u32(0x1237)
    divisor = u32(0x130c)
    third = struct.pack("<Q", quotient * divisor + remainder)
    fourth = struct.pack("<I", divisor)

    blocks = (first, second, third, fourth)
    expected = [u32(offset) for offset in (0x11cb, 0x11f4, 0x12bd, 0x12f7)]
    if [sum(block) for block in blocks] != expected:
        raise ValueError("The byte sums do not match")
    return b"".join(blocks).decode("ascii")


if __name__ == "__main__":
    kernel = solve(read_binary())
    print("Flag: CTFlearn{" + kernel + "}")
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{+Med1na_0udayas_Ha55an_Raba7}
```

I verified the kernel with the original x86-64 executable under Unicorn. On x86-64 Linux, we can run it directly.

```console
$ ./Rabat '+Med1na_0udayas_Ha55an_Raba7'
Hello CTFlearn.com Rabat Reversing Challenge by kcbowhunter
Your flag is: CTFlearn{+Med1na_0udayas_Ha55an_Raba7}
Congrats!! You found the flag!!
All Done!
```

The program echoes our argument inside `CTFlearn{}` before it checks the input. The congratulations message and exit status `0` confirm that the kernel passed. I also saw `Debugger Detected!!` on a slow emulator run because the program checks elapsed CPU cycles with `rdtsc`. The Python script reads the file directly, so its result is independent of timing.
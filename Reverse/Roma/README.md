## Roma

The main idea is to use Roma's hidden debug options to find the comparison table, then use the same checks as the executable to recover one character at a time.

#### Step-1

We are given [`Roma.zip`](./Roma.zip). I extracted the archive and checked which functions were present in the executable.

```console
$ python3 -m zipfile -e Roma.zip extracted
$ ls -1 extracted
Roma
readme
reversing
sources.zip.enc
$ file extracted/Roma
extracted/Roma: ELF 64-bit LSB pie executable, x86-64, version 1 (SYSV), dynamically linked, interpreter /lib64/ld-linux-x86-64.so.2, BuildID[sha1]=382f49bb7bca7718275924e052bb92c174413641, for GNU/Linux 3.2.0, not stripped
$ nm -nC extracted/Roma | grep -E 'Sardinia|Lazio|Abruzzo|Lombardi|Calabria|Apulia|Tuscany|Umbria'
00000000000013f0 T Sardinia(int, char**, char*, bool&, bool&)
00000000000015b0 T Lazio(char*, char*)
0000000000001690 T Abruzzo()
0000000000001770 T Lombardi()
0000000000001b80 T Calabria(char const*, bool)
0000000000004048 B Umbria
0000000000004050 B Tuscany
0000000000004060 B Apulia
```

The readme identifies this as version 2 and calls the text inside `CTFlearn{...}` the kernel. I followed the calls in `main` from `Sardinia`, which reads the command-line arguments, to `Calabria`, which checks the kernel.

#### Step-2

In `Sardinia`, the comparisons at `0x1530` and `0x1556` check for `v` and `d` after a hyphen. The order matters. Passing `-v` after the flag prints the result for each character, and adding `-d` after that makes `Abruzzo` write `rawdata.txt`.

I tried a one-character kernel to see what Roma prints. The commands below use x86-64 Linux syntax. I used QEMU to run the executable on ARM.

```console
$ chmod +x extracted/Roma
$ ./extracted/Roma 'CTFlearn{A}' -v -d | grep '^Kernel'
Kernel[  0] 'A' ascii  65 maps to position  174 0x4b553719
$ head -n 6 rawdata.txt
The flag is hidden somewhere in these bytes
Can you locate these bytes in the Roma exe using Ghidra/IDA?
Rouen does not include a dump like this :-)
   0) 0x759f7565
   1) 0x4e10b5f6
   2) 0x60c0faf7
```

The first three entries give us a way to locate the table in the file. The executable stores each 32-bit integer in little-endian order, so `0x759f7565` appears as `65 75 9f 75`.

```console
$ python3 -c 'from pathlib import Path; print(hex(Path("extracted/Roma").read_bytes().index(bytes.fromhex("65759f75 f6b5104e f7fac060"))))'
0x2240
```

I checked `Lombardi` and found that it copies 16 bytes at a time from `0x2240` through `0x263f` into `Apulia` at `0x4060`. That gives us `0x400 / 4 = 256` integers. The Python script can read them directly from the executable.

#### Step-3

`Lazio` checks the opening `CTFlearn{` and closing `}`, then copies the kernel into a separate buffer. Two comparisons in this function affect every character check that follows.

| Address | Test on the kernel | If true | If false |
| --- | --- | --- | --- |
| `0x15f9` | `kernel[7] == 'm'` | `Tuscany = 0xa2c8` | `Tuscany = 0x78b2` |
| `0x160c` or `0x1666` | `kernel[13] == 'T'` | `Umbria = 0x4fc1` | `Umbria = 0xe3f4` |

The indices start at zero. In `Calabria`, the program shifts the value from `Tuscany` left by 16 bits and adds the value from `Umbria`. That leaves just four possible seeds.

I followed the loop at `0x1bd0`. It multiplies the seed by `48271` and takes the remainder modulo `2147483647`. The loop stores this first result in `values[0]`.

```text
seed = (Tuscany << 16) + Umbria
repeat 256 times:
    seed = (seed * 48271) % 2147483647
    append seed to values
```

#### Step-4

The comparison at `0x1c94` requires a 20-byte kernel. I followed the loop at `0x1c43` to see how it checks each byte. It loads the candidate byte `c` into `esi` and the generated value at position `i` into `eax`.

The first two `lea` instructions calculate `9*c` and then `c + 4*(9*c) + 23`, which simplifies to `37*c + 23`. The following instructions multiply that result by `c`, add 9, multiply by `c*c` and add `c + 37`. The resulting divisor goes into `rcx`.

```asm
1c73  div   rcx
1c76  movzx edx, dl
1c79  add   edi, dword ptr [rsp + 4*rdx + 16]
1c7d  cmp   edi, dword ptr [r15 + 4*rdx]
```

`div` leaves the remainder in `rdx`. The next instruction keeps just its low byte, `dl`, giving a table index `j` between 0 and 255. Both the addition and the comparison use `j`.

```text
divisor = 37*c**4 + 23*c**3 + 9*c**2 + c + 37
j = (values[i] % divisor) & 0xff
match if values[j] + c == Apulia[j]
```

The divisor can exceed 32 bits. For instance, `m` gives `5252744699`. I kept the full value through the division and applied `& 0xff` only to the remainder.

Once the seed is fixed, each position can be checked independently. I tried the nonzero byte values at each position for all four seeds. Only `0xa2c8e3f4` gave a match at every position.

For the first character, `K` has ASCII value 75. The divisor is `1180456987`, and `values[0] % divisor` gives `0x2f431cfd`. The low byte is `0xfd`, so I checked slot 253.

```text
Apulia[253] - values[253] = 0x6e8dd43a - 0x6e8dd3ef = 75 = 'K'
```

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read the executable from the ZIP, reproduce the checks and confirm that the recovered characters at indices 7 and 13 select the same seed used to find them. It uses only the Python 3 standard library and runs without extracting or executing `Roma`.

```python
#!/usr/bin/env python3
from itertools import product
from pathlib import Path
from struct import unpack_from
from zipfile import ZipFile


def generate(seed):
    values = []
    for _ in range(256):
        seed = (seed * 48271) % 2147483647
        values.append(seed)
    return values


def candidates(i, values, table):
    matches = []
    for c in range(1, 256):
        divisor = 37 * c**4 + 23 * c**3 + 9 * c**2 + c + 37
        # Calabria keeps the low byte of the remainder.
        j = (values[i] % divisor) & 0xff
        if values[j] + c == table[j]:
            matches.append(c)
    return matches


def solve(binary):
    # Lombardi copies these 256 little-endian integers into Apulia.
    table = unpack_from("<256I", binary, 0x2240)
    solutions = []

    # Lazio selects the two halves of the seed using kernel[7] and kernel[13].
    for is_m, is_t in product((False, True), repeat=2):
        high = 0xa2c8 if is_m else 0x78b2
        low = 0x4fc1 if is_t else 0xe3f4
        values = generate((high << 16) | low)
        choices = [candidates(i, values, table) for i in range(20)]

        for kernel in product(*choices):
            if (kernel[7] == ord("m"), kernel[13] == ord("T")) == (is_m, is_t):
                solutions.append(bytes(kernel))

    if len(solutions) != 1:
        raise ValueError(f"Expected one kernel, found {len(solutions)}")
    return solutions[0].decode("ascii")


if __name__ == "__main__":
    with ZipFile(Path(__file__).with_name("Roma.zip")) as archive:
        binary = archive.read("Roma")
    print("Flag: CTFlearn{" + solve(binary) + "}")
```

#### Step-6

Running the script gives us the flag. The kernel has `m` at index 7 and uppercase `O` at index 13, which select `0xa2c8` and `0xe3f4` as expected.

```console
$ python3 exploit.py
Flag: CTFlearn{K1ng_R0mulus_Of_R0ma}
```

I passed it back to the original executable. Verbose mode reported a match for all 20 characters, and the normal run confirmed the flag.

```console
$ ./extracted/Roma 'CTFlearn{K1ng_R0mulus_Of_R0ma}' -v | grep -c 'Woot Woot'
20
$ ./extracted/Roma 'CTFlearn{K1ng_R0mulus_Of_R0ma}'
Welcome to the CTFlearn Roma Reversing Challenge! v2
Your flag is        : CTFlearn{K1ng_R0mulus_Of_R0ma}
Your flag kernel is : K1ng_R0mulus_Of_R0ma
Congratulations Dude!! You found the flag! CTFlearn{K1ng_R0mulus_Of_R0ma}

All Done Roma!
```
## arm arch

The main idea is to find out how the ARM executable packs the bits of the flag. The 33-character table hints at Base32, but replacing the alphabet alone gives us unreadable bytes. The order in which `encode()` takes the bits makes the difference.

#### Step-1

We are given [`arm.zip`](./arm.zip). I extracted `main` and checked which loader it expects and which symbols are available.

```console
$ unzip -q arm.zip main
$ readelf -lW main | grep interpreter
      [Requesting program interpreter: /system/bin/linker64]
$ nm -n main | grep -E ' (encode|main|table)$'
0000000000000744 T encode
0000000000000910 T main
0000000000002000 D table
```

This is a 64-bit ARM executable built for Android. It expects Android's `/system/bin/linker64`, which explains why having an ARM Linux machine alone might not be enough to run it.

I followed the calls in `main()`. It reads a line with `fgets()`, replaces the last character with a null byte to remove the newline, calls `encode()` and passes the result to `strcmp()`. If the two strings match, it prints `Nice job!`.

#### Step-2

The comparison string is at address `0x9fc` and the symbol `table` is at `0x2000`. I used the section headers to find their offsets in the file.

```console
$ readelf -SW main | grep -E ' \.(rodata|data) '
  [12] .rodata           PROGBITS        00000000000009fc 0009fc 00005f 01 AMS  0   0  1
  [18] .data             PROGBITS        0000000000002000 001000 000022 00  WA  0   0  1
$ strings -t x main | grep -E ' (9fc|1000) '
    9fc '"[+^][+`{..]__|!-;^#)_-"->@<)/@):<"@]_+\{.)@;`//-?~====
   1000 ~`"'^!@#$%&-+/|\ (){}[]<>:;,._*?=
```

The first string starts at file offset `0x9fc` in `.rodata`. The table starts at file offset `0x1000` in `.data`. Its first 32 characters represent the values 0 through 31, and the last character, `=`, is padding.

There is a literal space between the backslash and the opening parenthesis. It occupies index 16. Reading the table directly from the binary keeps every symbol in the right position.

#### Step-3

I tried translating the symbols to the standard Base32 alphabet. The decoded bytes started with `18 aa c2`, so I went back to the instructions that select each character from the table.

```console
$ aarch64-linux-gnu-objdump -d --disassemble=encode main | grep -E ' (7a4|7a8|7c0|7d4|7f8|86c):'
 7a4:	1acc216b 	lsl	w11, w11, w12
 7a8:	2a0b0108 	orr	w8, w8, w11
 7c0:	12001108 	and	w8, w8, #0x1f
 7d4:	39400128 	ldrb	w8, [x9]
 7f8:	13057d08 	asr	w8, w8, #5
 86c:	39408109 	ldrb	w9, [x8, #32]
```

The `lsl` and `orr` instructions add a new input byte above the bits still in the buffer. The `and` with `0x1f` takes the lowest five bits as an index into the table. After writing that symbol, the program shifts the buffer right by five bits. The load at `0x86c` reads `table[32]` for padding.

Standard Base32 reads the most significant bits first. This function emits the least significant bits first, so we need to put each five-bit value back into the buffer in that same order.

#### Step-4

I checked the first four symbols by hand. Their positions in the table are 3, 2, 21 and 12.

```text
Symbol    '    "    [    +
Index     3    2   21   12
```

The first two symbols give us ten bits. The first index goes into the lowest five bits and the next index starts at bit 5.

```text
3 | (2 << 5) = 0x43
0x43 & 0xff  = 0x43 = 'C'
```

After taking out the first byte, two bits remain. Both happen to be zero, but they still occupy two positions. The next two indices therefore start at bits 2 and 7.

```text
(21 << 2) | (12 << 7) = 0x654
0x654 & 0xff          = 0x54 = 'T'
```

This gives us the expected `CT` prefix. Removing the four trailing `=` characters leaves 52 symbols. Their 260 bits give us 32 complete bytes and four unused zero bits.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read both strings and recover the flag using the Python 3 standard library. It reads the extracted `main` file if present and otherwise reads it directly from `arm.zip`.

```python
#!/usr/bin/env python3
from pathlib import Path
from zipfile import ZipFile


def read_binary():
    folder = Path(__file__).resolve().parent
    path = folder / "main"
    if path.is_file():
        return path.read_bytes()
    with ZipFile(folder / "arm.zip") as archive:
        return archive.read("main")


def decode(encoded, table):
    if len(table) != 33 or len(set(table)) != 33 or table[-1:] != b"=":
        raise ValueError("Invalid Base32 table")

    # Index 16 is a space. Only the final table entry is padding.
    alphabet = table[:32]
    symbols = encoded.rstrip(table[32:])
    result = bytearray()
    buffer = 0
    bits = 0

    for symbol in symbols:
        # The ARM encoder emits the lowest five bits first.
        buffer |= alphabet.index(symbol) << bits
        bits += 5

        if bits >= 8:
            result.append(buffer & 0xff)
            buffer >>= 8
            bits -= 8

    if buffer or bits >= 5:
        raise ValueError("Invalid trailing bits")
    return result.decode("ascii")


if __name__ == "__main__":
    binary = read_binary()
    encoded = binary[0x9fc:].split(b"\0", 1)[0]  # .rodata
    table = binary[0x1000:].split(b"\0", 1)[0]  # .data
    print("Flag: " + decode(encoded, table))
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{weird_base32_algorithm}
```

I also ran the original ARM64 `main()` and `encode()` functions under Unicorn, supplying the four C library calls for input, output, string length and comparison. With the full flag followed by a newline, the encoded result matched all 56 bytes of the target.

```text
Enter your flag:
Nice job!
```

Changing the first letter of `weird` to uppercase produced `Try again!`. Both paths return 0, so the printed message tells us whether the flag was accepted.
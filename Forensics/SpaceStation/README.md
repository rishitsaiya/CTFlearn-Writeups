## SpaceStation

The main idea is to use the two labels named in the embedded readme to locate the AES key and initialization vector (IV) in `Bangalore`, then use OpenSSL to decrypt `flag.enc`.

#### Step-1

We are given [`SpaceStation.jpg`](./SpaceStation.jpg). Python's `zipfile` module can read the ZIP archive inside the JPEG directly, so I used it to extract the challenge files.

```console
$ python3 -m zipfile -e SpaceStation.jpg extracted
$ ls -1 extracted
Bangalore
flag.enc
readme
```

I checked the `readme` for the OpenSSL command and the instructions for reading the key and IV.

```console
$ grep -E '^openssl enc|^The (key|iv) is ' extracted/readme
openssl enc -d -aes-256-cbc -in flag.enc -out flag -iv hexbytes -K hexbytes
The key is the first 32 bytes of the .text section _flagLoop label, skipping 00 bytes.
The iv is the first 16 bytes of the .data section _Welcome label, skipping 00 bytes.
```

The order of operations matters here. I have to skip each `00` byte as I go and keep reading until I have 32 bytes for the key and 16 bytes for the IV.

#### Step-2

I checked the executable format and used `objdump -t` to find the two labels and the next symbol after each one.

```console
$ file extracted/Bangalore
extracted/Bangalore: ELF 64-bit LSB executable, x86-64, version 1 (SYSV), statically linked, with debug_info, not stripped
$ objdump -t extracted/Bangalore | grep -E ' (_flagLoop|_Step1|welcome|noflag)$'
0000000000402000 l     O .data	0000000000000001 welcome
000000000040202f l     O .data	0000000000000001 noflag
0000000000401018 l       .text	0000000000000000 _flagLoop
000000000040105d l       .text	0000000000000000 _Step1
```

The readme calls the second label `_Welcome`. In this copy of `Bangalore`, the symbol is lowercase `welcome` at `0x402000`. The next symbols, `_Step1` and `noflag`, give us convenient stopping points for reading the two ranges.

#### Step-3

The symbol table gives virtual addresses. To read the same bytes from the file, I used `objdump -h` to find the virtual address (`VMA`) and file offset (`File off`) of each section.

```console
$ objdump -h extracted/Bangalore | grep -E 'Idx| \.text | \.data '
Idx Name          Size      VMA               LMA               File off  Algn
  0 .text         0000011d  0000000000401000  0000000000401000  00001000  2**4
  1 .data         0000055c  0000000000402000  0000000000402000  00002000  2**2
```

I subtracted the section's starting address from each symbol address, then added the section's file offset.

| Symbol | Section | File offset calculation |
| --- | --- | --- |
| `_flagLoop` | `.text` | `0x1000 + (0x401018 - 0x401000) = 0x1018` |
| `_Step1` | `.text` | `0x1000 + (0x40105d - 0x401000) = 0x105d` |
| `welcome` | `.data` | `0x2000 + (0x402000 - 0x402000) = 0x2000` |
| `noflag` | `.data` | `0x2000 + (0x40202f - 0x402000) = 0x202f` |

That gives us the Python slices `binary[0x1018:0x105d]` for the code and `binary[0x2000:0x202f]` for the welcome message.

#### Step-4

I checked all 69 bytes between `_flagLoop` and `_Step1` with `xxd`.

```console
$ xxd -g1 -s 0x1018 -l 69 extracted/Bangalore
00001018: 48 89 cf e8 3d 00 00 00 e8 49 00 00 00 e8 58 00  H...=....I....X.
00001028: 00 00 e8 66 00 00 00 88 87 5c 25 40 00 c6 87 5d  ...f.....\%@...]
00001038: 25 40 00 0a c6 87 5e 25 40 00 00 48 b8 5c 25 40  %@....^%@..H.\%@
00001048: 00 00 00 00 00 e8 62 00 00 00 48 ff c1 48 83 f9  ......b...H..H..
00001058: 1e 72 bd eb 4d                                   .r..M
```

The first two rows contain 32 bytes, but only 19 of them are nonzero. The third row adds another 13. That puts the 32nd nonzero byte at offset `0x1047`, the end of the third row. This is why I remove the zero bytes before taking `[:32]`.

I then checked the first 16 bytes at `welcome`.

```console
$ xxd -g1 -s 0x2000 -l 16 extracted/Bangalore
00002000: 48 65 6c 6c 6f 20 43 54 46 6c 65 61 72 6e 20 42  Hello CTFlearn B
```

Those 16 bytes spell `Hello CTFlearn B`, including the two spaces. There are no zero bytes to skip here. I kept both sequences in file order and used `.hex()` to format them for OpenSSL's `-K` and `-iv` options.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read both files from the original JPEG in memory. It uses the Python 3 standard library and requires `openssl` on the system path. The file offsets above are specific to the supplied `Bangalore` executable, so the script can use them directly without running `objdump` or executing `Bangalore`.

```python
#!/usr/bin/env python3
from pathlib import Path
from subprocess import check_output
from zipfile import ZipFile


def get_key_iv(binary):
    # File offsets in Bangalore, bounded by the next symbol in each section.
    loop = binary[0x1018:0x105d]     # _flagLoop to _Step1
    welcome = binary[0x2000:0x202f]  # welcome to noflag

    # The readme counts only nonzero bytes, in file order.
    key = loop.replace(b"\x00", b"")[:32]
    iv = welcome.replace(b"\x00", b"")[:16]
    if len(key) != 32 or len(iv) != 16:
        raise ValueError("Incomplete key or IV in Bangalore")
    return key, iv


def decrypt(ciphertext, key, iv):
    command = [
        "openssl", "enc", "-d", "-aes-256-cbc",
        "-iv", iv.hex(), "-K", key.hex(),
    ]
    return check_output(command, input=ciphertext).decode("ascii")


if __name__ == "__main__":
    with ZipFile(Path(__file__).with_name("SpaceStation.jpg")) as archive:
        binary = archive.read("Bangalore")
        ciphertext = archive.read("flag.enc")

    key, iv = get_key_iv(binary)
    print("Flag: " + decrypt(ciphertext, key, iv))
```

#### Step-6

Running the script with `SpaceStation.jpg` beside it gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{SpaceX_Is_The_Next_Generation}
```

I re-encrypted the exact plaintext with the same key and IV. All 48 bytes matched the original `flag.enc`.
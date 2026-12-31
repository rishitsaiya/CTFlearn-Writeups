## TheVault

The main idea is to look between the end of the JPEG and the start of the embedded ZIP. That gap holds 27 printable characters, and the two hints in the JPEG tell us how to read them.

#### Step-1

We are given [`TheVault.zip`](./TheVault.zip). I extracted it to see what came with the image.

```console
$ python3 -m zipfile -e TheVault.zip vault
$ ls -1 vault
ExtractBytes.py
Jpeg1.py
Vault.jpg
readme
```

The `readme` says the colors in the poem are a distraction and points us to the last two lines. I checked the strings at the start of the JPEG for more clues.

```console
$ strings -n 6 vault/Vault.jpg | head -7
CTFlearn{R0ses_Are_Red!}
Roses are Red
Violets are Blue
What is in this Vault
Is not meant for you
Hint 0: Printable ascii characters are the best!
Hint 1: Tor spelled backwards is???
```

The first line looks like a flag, but it just repeats the part of the poem the author told us to ignore. The two hints below it point to printable ASCII and `ROT`, which is `Tor` backwards.

#### Step-2

I ran the supplied `Jpeg1.py` to compare the end of the image with the size of the file.

```console
$ python3 vault/Jpeg1.py vault/Vault.jpg | grep -E 'Read | EOI ' | tr -s '[:blank:]' ' '
Read 266845 bytes from vault/Vault.jpg
14 0xffd9 EOI 266524 0x04111c 0 0x0000
```

The end-of-image marker (`ff d9`) starts at offset `266524` and takes up two bytes. That leaves `266845 - 266526 = 319` bytes after the image. I used `xxd` to see what follows the marker.

```console
$ xxd -g1 -s 0x4111c -l 144 vault/Vault.jpg
0004111c: ff d9 54 a4 65 fc b7 ec 57 87 c6 ad 7d f6 f4 90  ..T.e...W...}...
0004112c: 76 93 72 a3 9f 24 8f 88 20 b8 9f 2d a3 d0 b3 64  v.r..$.. ..-...d
0004113c: 8b 79 db b3 cf 21 cb f1 e7 29 c0 e4 70 c5 8b 5e  .y...!...)..p..^
0004114c: e9 76 b4 70 de 65 d8 85 da 79 f9 76 ae 70 99 e6  .v.p.e...y.v.p..
0004115c: 5e ee cb 92 41 eb bd f4 20 9d f1 76 a5 83 2b bd  ^...A... ..v..+.
0004116c: 8e 9c 2f f3 ad ff d9 50 4b 03 04 0a 00 09 00 00  ../....PK.......
0004117c: 00 89 50 62 51 a0 e8 b1 cb 22 00 00 00 16 00 00  ..PbQ...."......
0004118c: 00 10 00 1c 00 6e 6f 74 5f 74 68 65 5f 66 6c 61  .....not_the_fla
0004119c: 67 2e 74 78 74 55 54 09 00 03 11 3c a0 5f 96 3c  g.txtUT....<._.<
```

Another `ff d9` appears at `0x41171`, immediately before the ZIP signature `50 4b 03 04`. The filename in the ZIP header is `not_the_flag.txt`. The last two lines of the poem made sense here. I left the ZIP alone and looked at the 83 bytes between the two markers, from `0x4111e` up to but excluding `0x41171`.

#### Step-3

I used the supplied `ExtractBytes.py` to copy those bytes. For a positive length, the script writes `data[offset:offset+length-1]`. Python excludes the end of a slice, so I passed `84` to get exactly `83` bytes.

```console
$ python3 vault/ExtractBytes.py vault/Vault.jpg vault/trailer.bin 266526 84
Extract Raw Bytes From A File
Read  266845  bytes from file  vault/Vault.jpg
All Done!
$ wc -c < vault/trailer.bin
83
```

Following the first hint, I kept only printable ASCII characters. Setting `LC_ALL=C` makes `[:print:]` match bytes from 32 through 126, including spaces.

```console
$ LC_ALL=C tr -cd '[:print:]' < vault/trailer.bin
TeW}vr$ -dy!)p^vpeyvp^A v+/
```

There are 27 characters here. Both spaces are part of the message.

#### Step-4

The second hint suggests a rotation. I compared the first three stored characters with the start of `CTFlearn{`.

| Stored | Expected | Difference in ASCII values |
| --- | --- | --- |
| `T` | `C` | 84 - 67 = 17 |
| `e` | `T` | 101 - 84 = 17 |
| `W` | `F` | 87 - 70 = 17 |

The first three characters all moved forward by 17. To undo that rotation, I subtracted 17 and wrapped around the 95 printable ASCII characters. Subtracting 32 first puts the characters in the range 0 through 94.

```text
decoded = 32 + (stored - 32 - 17) % 95
```

The first space is a useful check. It is the eighth character, where we expect the `n` in `CTFlearn`. The formula gives `32 + (32 - 32 - 17) % 95 = 110`, which is exactly `n`. The second space also becomes `n`, this time in `M0ney`.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read `Vault.jpg` directly from the original archive using the Python 3 standard library. The EXIF thumbnail has its own `ff d9`, so I searched backwards from the marker before the ZIP to find the end of the main image.

```python
#!/usr/bin/env python3
from pathlib import Path
from zipfile import ZipFile


def get_trailer(jpeg):
    # An extra JPEG end marker sits directly before the embedded ZIP.
    before_zip, boundary, _ = jpeg.partition(b"\xff\xd9PK\x03\x04")
    if not boundary:
        raise ValueError("Missing ZIP boundary")

    # Search backwards to skip the earlier marker in the EXIF thumbnail.
    _, marker, trailer = before_zip.rpartition(b"\xff\xd9")
    if not marker or not trailer:
        raise ValueError("Missing data after the main image")
    return trailer


def solve(trailer):
    # Keep spaces as well as punctuation in the 95-character ASCII alphabet.
    printable = [b for b in trailer if 32 <= b <= 126]
    flag = "".join(chr(32 + (b - 32 - 17) % 95) for b in printable)
    if not (flag.startswith("CTFlearn{") and flag.endswith("}")):
        raise ValueError("Unexpected flag format")
    return flag


if __name__ == "__main__":
    with ZipFile(Path(__file__).with_name("TheVault.zip")) as archive:
        jpeg = archive.read("Vault.jpg")
    print("Flag: " + solve(get_trailer(jpeg)))
```

#### Step-6

Running the script from the challenge directory gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{Show_Me_The_M0ney}
```

I rotated the flag forward by 17 and matched all 27 characters against the printable bytes from Step-3. The `0` in `M0ney` is a zero.
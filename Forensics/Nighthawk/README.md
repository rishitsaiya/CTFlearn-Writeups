## Nighthawk

The main idea is to find the four labels in the JPEG metadata whose initials spell `FLAG`. The bytes that follow them have a repeating pattern, and the given prefix `CTFlearn{` tells us how to read it.

#### Step-1

We are given [`Nighthawk.jpg`](./Nighthawk.jpg). I started with `strings` to see if the flag was present in plain text. Four unusual labels caught my eye, so I filtered the output and kept the hexadecimal offsets.

```console
$ strings -n 6 -t x Nighthawk.jpg | grep "<'"
   4f7c " id="<'Fstop'>
   4f8c <'Light'>
   4f96 <'Activity'>
   4fa3 <'Grid'>:
```

The first letters of `Fstop`, `Light`, `Activity` and `Grid` spell `FLAG`. Only `Grid` ends with a colon, so I checked what followed it.

#### Step-2

I used `xxd` to inspect the labels and find the start of the JPEG segment.

```console
$ xxd -g1 -s 0x4f40 -l 112 Nighthawk.jpg
00004f40: 73 00 52 00 47 00 42 ff e3 01 0a 68 74 74 70 3a  s.R.G.B....http:
00004f50: 2f 2f 6e 73 2e 61 64 6f 62 65 2e 63 6f 6d 2f 78  //ns.adobe.com/x
00004f60: 61 70 2f 31 2e 30 2f 00 3c 3f 78 70 61 63 6b 65  ap/1.0/.<?xpacke
00004f70: 74 20 62 65 67 69 6e 3d 22 ef bb bf 22 20 69 64  t begin="..." id
00004f80: 3d 22 3c 27 46 73 74 6f 70 27 3e 04 3c 27 4c 69  ="<'Fstop'>.<'Li
00004f90: 67 68 74 27 3e 05 3c 27 41 63 74 69 76 69 74 79  ght'>.<'Activity
00004fa0: 27 3e 06 3c 27 47 72 69 64 27 3e 3a 07 44 04 03  '>.<'Grid'>:.D..
```

At offset `0x4f47`, the bytes `ff e3` mark an APP3 segment. The next two bytes, `01 0a`, give its length in big-endian order. This length includes the two length bytes and excludes the marker, so the next segment starts at `0x4f47 + 2 + 0x010a = 0x5053`.

The four labels have consecutive separator bytes, `04`, `05`, `06` and `07`. Immediately after `<'Grid'>:` and its `07` separator, the data starts at `0x4fad` with `44 04 03`.

#### Step-3

I checked the end of the APP3 segment to see how much data to read.

```console
$ od -Ax -tx1 -j 0x5010 -N 69 Nighthawk.jpg
005010 6c 16 07 20 20 20 20 20 20 20 20 20 20 20 20 20
005020 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20 20
*
005050 20 20 20 ff db
005055
```

The last group is `6c 16 07`. From `0x5013` up to the next marker `ff db` at `0x5053`, there are 64 spaces (`0x20`). The `*` in the output means that `od` skipped identical rows. Removing the spaces leaves `0x5013 - 0x4fad = 102` bytes.

The printable characters appeared three bytes apart. I changed the width of the hex dump to three bytes per row to check the pattern.

```console
$ xxd -g1 -c3 -s 0x4fad -l 27 Nighthawk.jpg
00004fad: 44 04 03  D..
00004fb0: 53 14 06  S..
00004fb3: 48 0f 1b  H..
00004fb6: 6a 06 0f  j..
00004fb9: 68 13 14  h..
00004fbc: 5e 1f 03  ^..
00004fbf: 76 13 0e  v..
00004fc2: 6a 03 03  j..
00004fc5: 21 07 15  !..
```

Only the first byte of each group is printable. Taking `data[::3]` gives us 34 characters.

```text
DSHjh^vj!G6]ram]mVP#<&CS[\uZ$Yqg|l
```

#### Step-4

I compared the first eight characters with the known prefix. Subtracting the expected ASCII value from the stored value gives a pattern that changes sign after each character.

| Stored | D | S | H | j | h | ^ | v | j |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Expected | C | T | F | l | e | a | r | n |
| Difference | +1 | -1 | +2 | -2 | +3 | -3 | +4 | -4 |

The next stored character is `!` (33). Subtracting 5 gives 28, but the next character in the prefix should be `{` (123). The difference is exactly 95, the number of printable ASCII characters from 32 through 126.

So the shifts wrap around that range. For each zero-based position `i`, I used `i // 2 + 1` as the shift and changed its sign at odd positions. Subtracting 32 before taking the remainder keeps the result in the printable range once we add 32 back.

```text
decoded = 32 + (stored - 32 - shift) % 95

D    32 + (68 - 32 - 1) % 95 = 67  = C
S    32 + (83 - 32 + 1) % 95 = 84  = T
!    32 + (33 - 32 - 5) % 95 = 123 = {
```

#### Step-5

I wrote [`exploit.py`](./exploit.py) to follow the JPEG segment lengths, locate the APP3 data and recover the flag using the Python 3 standard library.

```python
#!/usr/bin/env python3
from pathlib import Path


def get_payload(jpeg):
    if not jpeg.startswith(b"\xff\xd8"):
        raise ValueError("Missing JPEG signature")

    # Walk the header segments up to the start of the image scan.
    offset = 2
    while offset + 4 <= len(jpeg):
        marker = jpeg[offset:offset + 2]
        if marker in (b"\xff\xda", b"\xff\xd9"):
            break

        # The segment length includes its own two bytes but excludes the marker.
        size = int.from_bytes(jpeg[offset + 2:offset + 4], "big")
        end = offset + 2 + size
        if size < 2 or end > len(jpeg):
            raise ValueError("Invalid JPEG segment length")

        if marker == b"\xff\xe3":
            segment = jpeg[offset + 4:end]
            _, delimiter, data = segment.partition(b"<'Grid'>:\x07")
            if delimiter:
                return data.rstrip(b" ")
        offset = end

    raise ValueError("Could not find the APP3 payload")


def solve(data):
    if not data or len(data) % 3:
        raise ValueError("Expected groups of three bytes")

    flag = ""
    for i, value in enumerate(data[::3]):
        # Undo the shifts +1, -1, +2, -2, ... within printable ASCII.
        shift = i // 2 + 1
        if i % 2:
            shift = -shift
        flag += chr(32 + (value - 32 - shift) % 95)
    return flag


if __name__ == "__main__":
    jpeg = Path(__file__).with_name("Nighthawk.jpg").read_bytes()
    print("Flag: " + solve(get_payload(jpeg)))
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{L0ckheed_F-117_Nighthawk}
```

I applied the original shifts to the recovered flag and compared the result with the first byte of each group. All 34 characters matched, including the digit zero in `L0ckheed`.
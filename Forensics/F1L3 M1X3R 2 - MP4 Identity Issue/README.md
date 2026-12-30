## F1L3 M1X3R 2 - MP4 Identity Issue
The main idea finding the flag is repairing the boxes of an MP4 file, which is actually an M4A voice recording.

#### Step-1:
This is the message given to us:

```
My MP4 file has identity issues, he thinks he is something else! I'm sure he is just mixed up, but really, who knows?
We might be both right, We might be both wrong.
```

After I downloaded `flag.mp4`, decoding it with `ffmpeg` gave only errors. So I checked the start of the file by `xxd flag.mp4 | head -1`.

Output:

```
00000000: 5245 444b 6d6f 6f76 0000 006c 6d76 6864  REDKmoov...lmvhd
```

An MP4 file is made of boxes. Each box starts with 4 bytes of size and 4 bytes of type, and the first box should be `ftyp`. Here the first box is `moov`, and its size is overwritten by the text `REDK`.

#### Step-2:
I went through all the boxes in the file:

| Offset | Box | Size |
| --- | --- | --- |
| `0x0` | `moov` | `REDK` |
| `0x18e1` | `ftyp` | `0x18` |
| `0x18f9` | `uuid` | `0x28` |
| `0x1921` | `mdat` | `REDK` |
| `0x6399a` | not a box, just a text message | |

So there are 3 problems:

- Size of `moov` is overwritten.
- Size of `mdat` is overwritten.
- The boxes are in the wrong order.

Also, `moov` has only one track, which is of type `soun`, and the title is `Recording (2)` by `Voice Recorder`. So it is not a video at all, it is an audio file. That is the identity issue in the question.

#### Step-3:
The correct values can be found from the file itself:

- `moov` - header and its children: `0x8 + 0x6c (mvhd) + 0x17c1 (trak) + 0xac (udta) = 0x18e1`
- `mdat` - `stsz` lists 1397 audio samples of `0x62069` bytes in total, and the header is 16 bytes: `0x62069 + 0x10 = 0x62079`. This ends exactly where the text message starts.
- Order - `stco` says that the audio data starts at `0x50`. This is possible only when `ftyp` and `uuid` come before `mdat`: `0x18 + 0x28 + 0x10 = 0x50`. So `moov` has to be at the end.

#### Step-4:
So I wrote this `F1L3_M1X3R_2-Fix.py` script to repair the file:

```py
import struct

with open("flag.mp4", "rb") as f:
    data = f.read()


def number(offset):
    return struct.unpack(">I", data[offset:offset + 4])[0]


# moov: its size is overwritten by "REDK", so add up the sizes of its children
moov_end = 8
while data[moov_end + 4:moov_end + 8] in (b"mvhd", b"trak", b"udta"):
    moov_end += number(moov_end)
moov = struct.pack(">I", moov_end) + data[4:moov_end]

# ftyp and uuid come after moov, and their sizes are correct
uuid_start = moov_end + number(moov_end)
mdat_start = uuid_start + number(uuid_start)

# mdat: its size is also "REDK", so use 16 bytes of header + all the audio samples listed in stsz
stsz = data.find(b"stsz") - 4
count = number(stsz + 16)
samples = sum(number(stsz + 20 + 4 * i) for i in range(count))
mdat_size = 16 + samples
mdat_end = mdat_start + mdat_size
mdat = struct.pack(">I", mdat_size) + data[mdat_start + 4:mdat_end]

# Original order of the boxes: ftyp, uuid, mdat, moov
with open("fixed.m4a", "wb") as f:
    f.write(data[moov_end:mdat_start] + mdat + moov)

print("Size of moov: " + hex(moov_end))
print("Size of mdat: " + hex(mdat_size))
print("Removed from the end: " + data[mdat_end:].decode())
```

#### Step-5:
When we execute this script by `python3 F1L3_M1X3R_2-Fix.py`, we get `fixed.m4a`.

Output:

```
Size of moov: 0x18e1
Size of mdat: 0x62079
Removed from the end: DELETETHIS MESSAGE, IT IS NOT A PART OF THE PROBLEM, IF YOU LIKE THE PROBLEM PLEASE LEAVE A LIKE ON THE CTFLEARN WEBSITE!
```

#### Step-6:
Now `fixed.m4a` plays properly. The volume is very low, so I increased it. It is a voice recording of 32 seconds, where the flag is spelled between 0:08 and 0:26. After `CTFlearn` and the open curly bracket, the characters are:

```
1 _ h 4 t 3 _ m 4 a _ 3 x t 3 n t 1 0 n
```

Then the curly bracket is closed. In the end, the speaker says that there are no caps, so all the letters are in lowercase.

#### Step-7:
Finally the flag becomes:
`CTFlearn{1_h4t3_m4a_3xt3nt10n}`
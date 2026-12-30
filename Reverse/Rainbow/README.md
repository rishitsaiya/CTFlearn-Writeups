## Rainbow
The main idea finding the flag is reversing a C++ binary which creates 255 animal objects, where only the `Bear` objects spell the flag.

#### Step-1:
After I downloaded `Rainbow.zip`, I got 3 files:

- `Rainbow` - stripped 64-bit ELF binary
- `RainbowSources.zip.enc` - source code of the challenge, encrypted with the flag
- `readme` - says that it is a C++ program with objects created on the heap and one level of inheritance

#### Step-2:
I tried `strings Rainbow` first.

Output:

```
...
CTFlearn{Reversing_Is_Awesome!!!}
...
CTFlearn{Reversing_Is_Easy!!!}
...
6Animal
4Bear
4Lion
5Tiger
5Hippo
7Giraffe
5Rhino
7Cheetah
```

Both of these flags are fake. The interesting part is the last 8 lines, which are the C++ class names: a base class `Animal` and 7 classes derived from it.

#### Step-3:
As the binary is stripped, I started from **main()** in the disassembly. It does the following:

- Takes the flag as an argument or from input, and the length has to be exactly 27 (`0x1b`).
- Creates a `Zoo` object and calls 3 functions on it: `AddAnimals` (`0x4700`), `CheckFlag` (`0x4410`) and `CheckResults` (`0x4450`).

The names of these functions are from the source code, which I could decrypt after getting the flag.

#### Step-4:
`AddAnimals` creates 255 animals one after another, all with the same pattern:

```asm
mov    ecx,0xbe1c8851
mov    edx,0x8e7036a1
mov    rsi,rbp
mov    rdi,rax
mov    r12,rax
call   4640              ; constructor of Bear
```

The constructor stores `ecx ^ edx` as the value of that animal.

#### Step-5:
Every class has its own `CheckFlag`, but all of them jump to the same function at `0x4320` with their own `counts` array. In C++, it looks like this:

```cpp
int pos = counts[0]++;       // position in the flag
counts[2]++;                 // number of calls

if (pos < userflag.length())
{
    unsigned char c = (value % 1000) ^ 0xcb;
    if (c != userflag[pos])
        counts[1]++;         // number of wrong characters
}
```

The `% 1000` is not visible directly, because the compiler changes it to a multiplication by `0x10624dd3` and a right shift by 38.

As `counts` is separate for each class, the 1st `Bear` checks the 1st character of the flag, the 2nd `Bear` checks the 2nd character and so on. It is the same for the other classes.

#### Step-6:
`CheckResults` returns true if any one of the 7 classes has 0 wrong characters. So the flag is hidden in the objects of only one class, and we just need to decode the values class by class.

So I wrote this `Rainbow-Flag.py` script to get the flag:

```py
import re
import struct

# Address of each constructor -> class name
constructors = {
    0x4640: "Bear",
    0x8040: "Lion",
    0x8140: "Tiger",
    0x8250: "Hippo",
    0x8360: "Giraffe",
    0x8470: "Rhino",
    0x8580: "Cheetah",
}

# Every animal is created with the same instructions:
#   mov ecx, imm32 ; mov edx, imm32 ; mov rsi, rbp ; mov rdi, rax ; mov r12, rax ; call constructor
pattern = re.compile(
    rb"\xb9(.{4})\xba(.{4})\x48\x89\xee\x48\x89\xc7\x49\x89\xc4\xe8(.{4})", re.DOTALL
)

with open("Rainbow", "rb") as f:
    binary = f.read()

letters = {name: "" for name in constructors.values()}
count = 0

for match in pattern.finditer(binary):
    ecx = struct.unpack("<I", match.group(1))[0]
    edx = struct.unpack("<I", match.group(2))[0]
    offset = struct.unpack("<i", match.group(3))[0]

    # In this binary the file offset of .text is same as its address, so this is the call target
    name = constructors[match.end() + offset]

    value = ecx ^ edx                                    # done in the constructor
    letters[name] += chr(((value % 1000) ^ 0xCB) & 0xFF)  # done in CheckFlag
    count += 1

print("Number of animals: " + str(count))

for name, text in letters.items():
    print("{:8}({}) {}".format(name, len(text), text))

for text in letters.values():
    if text.startswith("CTFlearn{"):
        print("\nFlag: " + text)
```

#### Step-7:
When we execute this script by `python3 Rainbow-Flag.py`, we get the flag.

Output:

```
Number of animals: 255
Bear    (27) CTFlearn{Yell0w_Br1ck_R0ad}
Lion    (34) *$HeLX"v/5O'~!S0E;M 'B^AM{\oVV23|_
Tiger   (42) `SbWZqv,utlem\<"TcE 8fN4H1ULD#a.I\S04h4YOW
Hippo   (34) bKopo;.UJ\&Pky.f|TQ{B^]IK!ve\U4{4K
Giraffe (40) [=[$NO+^&8hwbJ-&)@*iBV$\@./?1fa4ON&W [(X
Rhino   (40) s;|m@#-'8.Xp>G6bJg#_d\DA;$=8zaIQ>*.Ez\0W
Cheetah (38) \J@!Q~M-5xl9b!&(RCs%gZ{dI-@N{qhKVYG~@\

Flag: CTFlearn{Yell0w_Br1ck_R0ad}
```

Only `Bear` has exactly 27 objects. All the other classes are just random characters.

#### Step-8:
To verify it, I gave the flag to the binary:

```
$ ./Rainbow 'CTFlearn{Yell0w_Br1ck_R0ad}'
...
Congratulations!! You found the flag: CTFlearn{Yell0w_Br1ck_R0ad}
```

The flag also decrypts the source code. The command in `readme` has the cipher as `-aes-cbc-256`, which gives `Unknown cipher` on OpenSSL 3, so I used `-aes-256-cbc`:

```
openssl enc -d -aes-256-cbc -pbkdf2 -k 'CTFlearn{Yell0w_Br1ck_R0ad}' -in RainbowSources.zip.enc -out RainbowSources.zip
```

#### Step-9:
Finally the flag becomes:
`CTFlearn{Yell0w_Br1ck_R0ad}`
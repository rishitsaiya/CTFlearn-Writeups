## Rouen
The main idea finding the flag is to extract the table from the binary without running it, and then brute force each character of the flag along with the hidden conditions which change the constants.

#### Step-1:
After I downloaded `Rouen_1.zip`, I got 4 files:

- `Rouen` - 64-bit ELF binary, not stripped
- `sources.zip.enc` - source code of the challenge, encrypted with the flag
- `readme` - says that there are two solutions, but it should be obvious which one is correct
- `reversing` - links to learn reversing

#### Step-2:
I tried to run it with a random flag by `./Rouen 'CTFlearn{test}'`.

Output:

```
Welcome to the CTFlearn Rouen Reversing Challenge! v3
Woot Woot!! Hi angr.io, the flag is right here!
Flag kernel is: test
CTFlearn: Bad Flag!
```

The line about `angr.io` is always printed, so it is just to trick the tool. `strings Rouen` also gives `CTFlearn{angr_is_awesome}`, which is a fake flag. The part inside the curly brackets is called the kernel.

#### Step-3:
From the disassembly, I found that the constants used to check the flag depend on the flag which we give:

| Condition | Function | If true | If false |
| --- | --- | --- | --- |
| `kernel[1] == 'T'` | `VergersDeRomilly` | `0xb1c7` | `0x2e3f` |
| 2 seconds or less from the start | `VergersDeRomilly` | `0x7a9d0000` | `0xb7e40000` |
| `kernel[3] == 'm'` | `CalvadosBoulard` | `0x82` | `0xe7` |
| `kernel[17] == 'a'` | `CalvadosBoulard` | `0xa2` and `0xabcd` | `0xb1` and `0x1234` |
| `kernel[25] == 'd'` | `CalvadosBoulard` | `0xb9` | `0xc4` |
| `kernel[27] == 'b'` | `CalvadosBoulard` | `0x21` | `0xc4` |

The second condition is for anti-debugging. `GrosHorloge` gets the time by `gettimeofday()` when the program starts and again before the check. So if we stop in `gdb` for more than 2 seconds, even the correct flag gives `Bad Flag!`.

The binary does not tell us which of these constants are the correct ones. All the other constants are decoys, as they are overwritten before they are used.

#### Step-4:
The flag is checked in 3 parts.

`ClaudeMonet` fills a table of 2048 numbers. It is a very big function (17 KB), but it only stores constants.

`CidreriePonpon` decrypts this table by XOR with random numbers:

```c
x = 0x2e3f + 0x7a9d0000;     // depends on the conditions
for (i = 0; i < 2048; i++)
{
    x = x * 48271 % 0x7fffffff;
    table[i] ^= x;
}
```

`MaisonPinel` makes one more list of 2048 random numbers in the same way, which I named `keys`, and then checks each character:

```c
x = 0xabcdabcd;              // depends on the conditions
for (i = 0; i < strlen(kernel); i++)
{
    c = kernel[i];
    x = x * 48271 % 0x7fffffff;
    index = (43*c*c*c + 13*c*c + 7*c + x) % (17*c*c + 7*c) % 2048;
    if (c + keys[index] != table[index])
        return false;
}
return strlen(kernel) == 34;
```

#### Step-5:
As each character is checked separately, we can try all the characters for each position. The only problem is that we don't know the correct constants. But there are only 6 conditions, which means 2^6 = 64 combinations, and wrong constants will not give a valid character for all the 34 positions.

So I wrote this `Rouen-Flag.py` script to get the flag. It reads the table from the instructions of `ClaudeMonet` in the file, so we don't need `gdb` and the timer does not matter:

```py
import itertools
import struct

with open("Rouen", "rb") as f:
    binary = f.read()


def number(pos, size):
    return int.from_bytes(binary[pos:pos + size], "little")


# Part 1: ClaudeMonet() only has instructions which store constants in the table,
# so read those instructions from the file instead of running the binary
table = bytearray(0x2000)
registers = {}
pos = 0x1afc                                                     # first store in ClaudeMonet()

while binary[pos:pos + 4] != b"\x48\x83\xc4\x08":                # add rsp, 8 (end of the function)
    if binary[pos] == 0x48 and binary[pos + 1] >= 0xb8:          # movabs register, constant
        registers[binary[pos + 1] - 0xb8] = number(pos + 2, 8)
        pos += 10
        continue
    if binary[pos:pos + 3] == b"\x48\x8b\x05":                   # mov rax, [Beurre] (address of the same table)
        pos += 7
        continue

    from_register = binary[pos] == 0x48                          # mov [rax + offset], register
    pos += 2 if from_register else 1                             # or mov [rax + offset], constant
    modrm = binary[pos]
    size = {0: 0, 1: 1, 2: 4}[modrm >> 6]                        # number of bytes used for the offset
    offset = number(pos + 1, size)
    pos += 1 + size

    if from_register:
        table[offset:offset + 8] = registers[(modrm >> 3) & 7].to_bytes(8, "little")
    else:
        table[offset:offset + 4] = binary[pos:pos + 4]
        pos += 4

table = struct.unpack("<2048I", table)


def generator(x):
    return x * 48271 % 0x7fffffff


# Part 2: get the possible characters of each position for the given conditions
def decode(T, m, a, d, b, fast):
    # CidreriePonpon()
    x = (0xb1c7 if T else 0x2e3f) + (0x7a9d0000 if fast else 0xb7e40000)
    data = []
    for value in table:
        x = generator(x)
        data.append(value ^ x)

    # MaisonPinel()
    x = (0x82 if m else 0xe7) << 24
    x += (0xa2 if a else 0xb1) << 16
    x += (0xb9 if d else 0xc4) << 8
    x += 0x21 if b else 0xc4
    keys = []
    for i in range(2048):
        x = generator(x)
        keys.append(x)

    seed = 0xabcd if a else 0x1234
    x = (seed << 16) + seed
    letters = []
    for i in range(34):
        x = generator(x)
        found = ""
        for c in range(33, 127):
            index = (43 * c**3 + 13 * c**2 + 7 * c + x) % (17 * c**2 + 7 * c) % 2048
            if c + keys[index] == data[index]:
                found += chr(c)
        letters.append(found)
    return letters


# Part 3: try all the 64 combinations of the 6 conditions
for conditions in itertools.product([True, False], repeat=6):
    letters = decode(*conditions)
    if not all(letters):
        continue

    print("Conditions (T, m, a, d, b, fast): " + str(conditions))
    for kernel in itertools.product(*letters):
        kernel = "".join(kernel)
        # The characters should agree with the conditions we used
        actual = (kernel[1] == "T", kernel[3] == "m", kernel[17] == "a", kernel[25] == "d", kernel[27] == "b")
        result = "Flag: " if actual == conditions[:5] else "Rejected: "
        print(result + "CTFlearn{" + kernel + "}")
```

#### Step-6:
When we execute this script by `python3 Rouen-Flag.py`, we get the flag.

Output:

```
Conditions (T, m, a, d, b, fast): (False, False, True, True, False, True)
Rejected: CTFlearn{123R0uen__Cathedral_T0ur_ae_Beurre}
Flag: CTFlearn{123R0uen__Cathedral_T0ur_de_Beurre}
```

Only 1 combination out of 64 works. The conditions for `T`, `m` and `b` are traps, because their constants are correct only when the character does not match.

These are the two solutions mentioned in `readme`, as both `a` and `d` are valid at position 25. But the constant is correct only when `kernel[25]` is `d`, so the binary rejects the first one. Also, Tour de Beurre is the name of a tower of the Rouen Cathedral.

#### Step-7:
To verify it, I gave the flag to the binary by `./Rouen 'CTFlearn{123R0uen__Cathedral_T0ur_de_Beurre}'`.

Output:

```
Welcome to the CTFlearn Rouen Reversing Challenge! v3
Woot Woot!! Hi angr.io, the flag is right here!
Flag kernel is: 123R0uen__Cathedral_T0ur_de_Beurre
Woot Woot!! You found the flag CTFlearn{123R0uen__Cathedral_T0ur_de_Beurre}
```

The kernel also decrypts the source code:

```
openssl enc -d -aes-256-cbc -pbkdf2 -in sources.zip.enc -out sources.zip -k 123R0uen__Cathedral_T0ur_de_Beurre
```

#### Step-8:
Finally the flag becomes:
`CTFlearn{123R0uen__Cathedral_T0ur_de_Beurre}`
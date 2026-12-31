## Patcher

The main idea is to follow the code that runs before and after `main()`. One startup function reads our input. Another changes which function will check it when the program exits.

#### Step-1

We are given [`patcher`](./patcher), a stripped 64-bit Linux executable. The hint asks whether code can run before `main()`, so I started with the arrays of function pointers that the ELF loader uses during startup and shutdown.

```console
$ readelf -x .preinit_array -x .init_array -x .fini_array patcher | grep '0x00'
  0x00403d20 21164000 00000000                   !.@.....
  0x00403d28 d0124000 00000000 ae164000 00000000 ..@.......@.....
  0x00403d38 61174000 00000000                   a.@.....
  0x00403d40 a0124000 00000000 4c174000 00000000 ..@.....L.@.....
  0x00403d50 83184000 00000000                   ..@.....
```

Each pointer is eight bytes long and stored in little-endian order. For instance, `21164000 00000000` gives us the address `0x401621`. I followed the functions in the order they run.

| Section | Addresses in execution order |
| --- | --- |
| `.preinit_array` | `0x401621` |
| `.init_array` | `0x4012d0`, `0x4016ae`, `0x401761` |
| `.fini_array` | `0x401883`, `0x40174c`, `0x4012a0` |

The order of the last row matters. The program runs the entries in `.fini_array` backwards, so `0x401883` gets to change what `0x40174c` does.

#### Step-2

The entry point passes `0x40193f` to `__libc_start_main` as the address of `main()`. In the disassembly, `main()` prints a prompt, reads the input, XORs each byte with `0x34` and calls `memcmp()`. That looks like a complete flag check.

The first function in `.preinit_array`, at `0x401621`, explains why that check never runs. It calls `mprotect()` to make the code page writable, writes `c9 c3` at `0x40195a` and restores the page permissions. Those two bytes are `leave` and `ret`. When execution reaches that address, `main()` returns before it even prints the prompt.

So where does the prompt come from? The initializer at `0x401761` prints it, reads our input into `0x4040c0` and calls `0x40130c` to strip trailing whitespace, including the newline.

#### Step-3

I followed the input buffer to the exit function at `0x401883`. It passes the buffer and its length to a function called at `0x4018ab`. To find that call in the file, I used the address and file offset of `.text`.

```console
$ readelf -SW patcher | grep ' .text '
  [15] .text             PROGBITS        00000000004011f0 0011f0 000852 00  AX  0   0 16
$ xxd -g1 -s 0x18ab -l 5 patcher
000018ab: e8 c2 fa ff ff                                   .....
```

For instructions in `.text`, subtracting `0x400000` from the address gives us the file offset. The `e8` at offset `0x18ab` is a call with a signed displacement relative to the next instruction. On disk, `c2 fa ff ff` is `-0x53e`, so the call points to `0x4018b0 - 0x53e = 0x401372`.

The initializer at `0x4016ae` adds `0x40145e - 0x401372 = 0xec` to that displacement before we enter `main()`. This redirects the call to `0x40145e`, the function that actually checks the flag.

The next exit function, `0x40174c`, normally calls `0x401524` to print `Nope!`. If the check succeeds, `0x401883` adds `0x7d` to the displacement at `0x40175a`. That changes the destination to `0x4015a1`, which prints `Correct!`.

#### Step-4

The validator at `0x40145e` checks the input length and compares each character with an entry in a table. I read the instructions that set the length and locate the table.

```console
$ xxd -g1 -s 0x1484 -l 7 patcher
00001484: c7 45 ec 1f 00 00 00                             .E.....
$ xxd -g1 -s 0x149d -l 7 patcher
0000149d: 48 8d 05 bc 2b 00 00                             H...+..
```

The first instruction stores `0x1f`, so the flag must be 31 characters long. The second is a RIP-relative `lea`. Adding its displacement to the address of the next instruction gives `0x4014a4 + 0x2bbc = 0x404060`.

```console
$ readelf -SW patcher | grep ' .data '
  [25] .data             PROGBITS        0000000000404000 003000 00009e 00  WA  0   0 32
$ xxd -g1 -s 0x3060 -l 6 patcher
00003060: 99 00 72 00 81 00                                ..r...
```

The `.data` section starts at address `0x404000` and file offset `0x3000`. The table is `0x60` bytes into that section, which puts it at file offset `0x3060`. Reading the first three entries as little-endian 16-bit integers gives us `153`, `114` and `129`.

Before each comparison, the validator calls `0x4012d6`. The first two operations give us `x = 186 * c + 204`, where `c` is the character's ASCII value. The function then computes `(x * 0x709ad4e5) >> 39`. For printable ASCII inputs this gives the integer quotient `x // 291`. It multiplies that quotient by 291 and subtracts it from `x`, leaving the remainder `x % 291`.

I checked the first three letters of the flag prefix against the table.

```text
C    (186 * 67 + 204) % 291 = 153
T    (186 * 84 + 204) % 291 = 114
F    (186 * 70 + 204) % 291 = 129
```

All 95 printable ASCII characters give distinct results. We can build a lookup table once and use it to recover each of the 31 characters.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read the length and table address from the binary and recover the flag using the Python 3 standard library. The script reads the file without executing or modifying it.

```python
#!/usr/bin/env python3
import struct
from pathlib import Path


def get_targets(binary):
    # The validator stores the required length at 0x401484.
    count = struct.unpack_from("<I", binary, 0x1487)[0]
    if count != 31:
        raise ValueError("Expected 31 characters in the Patcher binary")

    # The lea at 0x40149d adds its displacement to the next instruction.
    displacement = struct.unpack_from("<i", binary, 0x14a0)[0]
    address = 0x4014a4 + displacement

    # Map the table address in .data to its file offset.
    offset = 0x3000 + (address - 0x404000)
    return struct.unpack_from(f"<{count}H", binary, offset)


def solve(targets):
    # Reproduce the arithmetic at 0x4012d6 for printable ASCII.
    lookup = {}
    for c in range(32, 127):
        value = (186 * c + 204) % 291
        lookup[value] = chr(c)

    return "".join(lookup[value] for value in targets)


if __name__ == "__main__":
    binary = Path(__file__).with_name("patcher").read_bytes()
    print("Flag: " + solve(get_targets(binary)))
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{p4tching_4nd_p4tching}
```

I verified the flag against the original x86-64 executable under QEMU. On x86-64 Linux, we can check it directly.

```console
$ chmod +x patcher
$ printf '%s\n' 'CTFlearn{p4tching_4nd_p4tching}' | ./patcher
Enter the flag: Correct!
```
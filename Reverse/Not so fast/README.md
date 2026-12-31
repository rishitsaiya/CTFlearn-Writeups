## Not so fast

The main idea is to figure out what the binary calculates for each character. By the time it gets to the last character, it removes 503,999 numbers just to find the smallest one.

#### Step-1

We are given a 64-bit, statically linked C++ executable, [`not_so_fast`](./not_so_fast). Since the binary still has its symbols, I started with `nm` to find the function that prints the flag.

```console
$ nm -nCS not_so_fast | grep -E ' (main$|print_flag|atad$|__static_initialization)'
0000000000403afc 0000000000000373 T print_flag()
0000000000403e6f 000000000000003f T main
000000000040aef2 0000000000008453 t __static_initialization_and_destruction_0(int, int)
000000000058a560 0000000000001200 B atad
```

`main()` prints `Watch carefully...` and calls `print_flag()`. Each iteration of the loop reads three 24-byte vectors from `atad` and prints one character. The size of `atad` gives us the flag length, `0x1200 / (3 * 24) = 64`.

#### Step-2

The `B` beside `atad` tells us that it lives in `.bss`. To find the values, I followed the code that fills it before `main()` runs. The initializer at `0x40aef2` writes the endpoints of each range to the stack.

```console
$ xxd -g1 -c7 -s 0xafab -l 14 not_so_fast
0000afab: c7 45 90 d2 34 0e 00  .E..4..
0000afb2: c7 45 94 f2 34 0e 00  .E..4..
```

These two instructions store `931026` and `931058` at `[rbp-0x70]` and `[rbp-0x6c]`. The last four bytes of each instruction give us the number in little-endian order. The stack offsets advance by four bytes and start over at `0x90` for each new vector.

The first three vectors give us the ranges for the first character.

```python
first  = [(931026, 931058), (876046, 876079), (282615, 282647)]
second = [(968152, 968174), (790352, 790368), (593804, 593813)]
third  = [(259451, 259535), (11, 18), (275666, 275672)]
```

`g()` expands each pair into all the integers from the lower endpoint through the upper endpoint. So the first pair gives us 33 numbers. If two ranges overlap, the common values appear twice.

#### Step-3

I followed the three vectors through `print_flag()` to see which values reach `func0()`.

| Vector | What the binary does | Value we need |
| --- | --- | --- |
| First | `a_func_worker()` finds the maximum by comparing pairs. `a_func()` removes all copies of that maximum and repeats until the remaining values are equal. | The smallest lower endpoint |
| Second | `c_func()` sorts the values in ascending order. `print_flag()` erases the first `n // 2` elements and takes the next one. | The upper median, `sorted_values[n // 2]` |
| Third | `d_func()` adds the values. `func1()` counts how many times it can subtract the number of elements from the sum. | The integer mean, `total // count` |

For the last character, the first vector expands to 504,000 distinct integers. We can get the same minimum by comparing just six lower endpoints. For the third vector, each range contributes `(lo + hi) * (hi - lo + 1) // 2` to the sum.

#### Step-4

`func0()` combines the three results with the character index `i`, starting at zero. It divides first and keeps the lowest seven bits of the quotient.

```python
character = chr(((3 * a * b + 8503 * i) // d) & 0x7f)
```

For the first character, the second vector has 50 elements. We take the value at index 25 even though there are two middle elements.

```python
a = 282615
b = 790367
d = 23986704 // 100                 # 239867
quotient = (3 * a * b) // d         # 2793667
print(chr(quotient & 0x7f))         # C
```

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read all 192 vectors from the binary and recover the flag using only the Python 3 standard library.

```python
#!/usr/bin/env python3
"""CTFlearn - Not so fast. Recover the flag from the range initializers."""

import re
import struct
from pathlib import Path


def get_vectors(binary):
    # Each vector starts at [rbp-0x70] and contains 3 to 6 pairs of uint32s.
    # Each endpoint is a 7-byte instruction: c7 45 <disp8> <imm32>.
    pattern = rb"\xc7\x45\x90.{4}(?:\xc7\x45.{5}){5,11}"
    offsets = bytes(range(0x90, 0xc0, 4))
    vectors = []
    for block in re.findall(pattern, binary, re.DOTALL):
        # The stack offsets advance by 4 bytes for each endpoint.
        if not offsets.startswith(block[2::7]):
            continue
        if len(block) % 14:
            raise ValueError("Incomplete range in the initializer")
        vectors.append(list(struct.iter_unpack("<3xI3xI", block)))

    if len(vectors) != 64 * 3:
        raise ValueError(f"Expected 192 vectors, found {len(vectors)}")
    return vectors


def solve(vectors):
    flag = ""
    for i in range(len(vectors) // 3):
        first, second, third = vectors[3 * i:3 * i + 3]

        # a_func removes the largest values until only the minimum remains.
        a = min(lo for lo, hi in first)

        # c_func sorts the values. print_flag then drops the first half.
        values = sorted(x for lo, hi in second for x in range(lo, hi + 1))
        b = values[len(values) // 2]

        # d_func computes the integer mean. Count overlapping ranges separately.
        total = sum((lo + hi) * (hi - lo + 1) // 2 for lo, hi in third)
        count = sum(hi - lo + 1 for lo, hi in third)
        d = total // count

        # func0 keeps the low 7 bits of the quotient.
        flag += chr(((3 * a * b + 8503 * i) // d) & 0x7f)

    return flag


if __name__ == "__main__":
    binary = Path(__file__).with_name("not_so_fast").read_bytes()
    print("Flag: " + solve(get_vectors(binary)))
```

#### Step-6

Running the script gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{1_70ld_y0u_n07_t0_bl1nk_bu7_y0u_d1d_n07_74k3_my_4dv1c3}
```
## Intrinsics Challenge

The main idea is reading the checks in the disassembly, and noticing that the later stages leak enough about the password to shrink a hopeless 2^128 search down to a few billion candidates that a short C program can brute force in seconds.

#### Step-1:

The zip has four files: `IntrinsicsChallenge.exe` (Windows build), `IntrinsicsChallenge.so` (Linux build), `IntrinsicsChallenge.enc` and a `Readme`. The README says the goal is to demonstrate Intel intrinsics, and that the `.enc` file is the C source, encrypted with the flag as the password:

```
openssl enc -d -aes-256-cbc -pbkdf2 -k '<flag>' -in IntrinsicsChallenge.enc -out IntrinsicsChallenge.c
```

The `.so` is a regular ELF that runs directly (no stripping). It prints `Enter a 16 bytes length password to get the flag`, so the real task is to find the 16-byte password that makes the binary print `Result: CTFlearn{...}`.

#### Step-2:

Disassembling `main` with `objdump -d -M intel` shows four stages after the input is read. Trailing whitespace is stripped with `isspace`, and the length must be exactly 16.

**Stage 1 - multiply and CRC32 chain.** The 16 bytes are treated as two little-endian 64-bit halves `lo` and `hi`. Eight times, the state is replaced by the full 128-bit product of its halves, and a CRC32 of the new 16-byte state is stored. The 8 CRCs (32 bytes) are compared to a constant with `memcmp`.

```python
for i in range(8):
    p = lo * hi
    lo, hi = p & (2**64 - 1), p >> 64
    crc[i] = crc32(pack('<QQ', lo, hi))
```

The `crc32` helper is the well-known snippet that adds `0xFF000000` to every table entry, which makes it equal to standard CRC-32 (I checked it against `zlib.crc32`).

**Stage 2 - nibble bit-lengths.** For every password character, the bit-length of its low nibble is XORed into `buf[2i]` and the bit-length of its high nibble into `buf[2i+1]`, where `buf` is the 32 CRC bytes (`lzcnt` is used for the bit-length). The result is compared to a second constant.

**Stage 3 - AVX2 output.** The 16 bytes become eight 16-bit words (`vpmovzxwd`), each word is squared (`vpmullw`/`vpmulhw`, shifted and OR-ed back together), `popcnt` of each 64-bit lane is added to that lane, the vector is XORed into `buf`, masked with `0x7f7f...` and added with signed saturation (`vpaddsb`) to a third constant. The 32 resulting bytes are printed as the flag.

#### Step-3:

The key observation is that `memcmp` has to pass at both checkpoints, so when stage 3 runs, `buf` is exactly the second constant. Two things follow:

- Stage 2 is a free leak. `const1 ^ const2` gives the low and high nibble bit-lengths of all 16 characters, which restricts each position to between 2 and 31 printable characters. Position 0 and 6 can only be `!` or `1`, for example.
- The flag only depends on the password through stage 3, and each group of 4 password characters (two words) maps to its own 8 flag bytes. If the flag is printable, every 4-character group can be filtered on its own.

Before relying on this I patched the two `je` instructions after the `memcmp` calls (`0xb77` and `0xc9f`) to `jmp`, and checked that my Python model of stages 2 and 3 matches the real binary's output byte for byte on a few arbitrary passwords.

With the nibble constraints plus "all 8 output bytes printable", the four 4-character groups shrink to:

```
group 0: 94 candidates
group 1: 889 candidates
group 2: 1074 candidates
group 3: 42 candidates
```

So the low 8 bytes have `94 * 889 = 83,566` candidates, the high 8 bytes have `1074 * 42 = 45,108`, and only `83,566 * 45,108 ≈ 3.77 billion` pairs need to be tested against the stage 1 chain.

#### Step-4:

3.77 billion pairs is too slow for Python, but is a quick job in C: for each pair, compute the 128-bit product, CRC it, and only when the first CRC matches run the rest of the chain.

```c
u128 p = (u128)lo * hi;
if (crc16((uint64_t)p, (uint64_t)(p >> 64)) == TARGET[0]) {
    if (chain(lo, hi)) printf("FOUND: ...");
}
```

One gotcha cost me a run: slice-by-8 CRC needs the plain CRC table, and the binary's table has the extra `0xFF000000` in every entry. Building slice-by-8 tables from the modified one gives wrong CRCs (my first run "found" a random-looking string, `1]Deo]!NtBhhslc%`, which was just a false positive). Using the plain table with init `0xFFFFFFFF` and a final XOR is equivalent to the binary's variant. After that the search finishes in about 13 seconds:

```
STAGE1 HIT: 1]fwo]1nuB^xsYc$
STAGE1 HIT: 1ntel_1ntrinsic$
FOUND: 1ntel_1ntrinsic$
```

Two candidates pass the first CRC (about what chance predicts), and only one passes all 8: `1ntel_1ntrinsic$`.

#### Step-5:

Running the real binary with the recovered password:

```
$ echo '1ntel_1ntrinsic$' | ./IntrinsicsChallenge.so
Enter a 16 bytes length password to get the flag
Result: CTFlearn{intrinsics_for_fast_computation!}
```

Using the flag as the key for the README's `openssl` command decrypts `IntrinsicsChallenge.enc` into the original C source, which also contains the flag in a `_DEBUG` block (`intrinsics_for_fast_computation!`).

#### Step-6:

Finally, the flag becomes: `CTFlearn{intrinsics_for_fast_computation!}`

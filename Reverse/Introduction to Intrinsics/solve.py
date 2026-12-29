"""
Intrinsics Challenge solver.

1. Rebuild the binary's checks in Python (CRC32 variant, nibble bit-lengths, AVX2 output stage).
2. Use the nibble bit-length constraints + "flag must be printable" to shrink each 4-char group.
3. Dump the candidate (low 8 bytes, high 8 bytes) halves and let brute.c try every pair
   against the 128-bit-multiply / CRC32 chain.
4. Recompute the flag from the recovered password.
"""
import itertools, struct, subprocess

# ---- constants from .rodata (0x10a0, 0x10d8, 0x1120) ----
C1 = bytes.fromhex('2f2515e34cd5ad1101513de5084840cacf9667675f931bcac66f66c3fa48ca0e')
C2 = bytes.fromhex('2e2711e04fd6ae12055239e6094a44c9cc9565645b901fc9c46c62c0f84bc90c')
C3 = bytes.fromhex('166cf5230a04592f3a6c3721070335000062260819f86c0a670f5409383a0c18')


def s8(v):
    return v - 256 if v > 127 else v


# ---- stage 2: per-character nibble bit-lengths (C1 ^ C2) ----
x = [a ^ b for a, b in zip(C1, C2)]
low_len, high_len = x[0::2], x[1::2]
cands = [[c for c in range(0x20, 0x7f)
          if (c & 0xF).bit_length() == low_len[i] and (c >> 4).bit_length() == high_len[i]]
         for i in range(16)]


# ---- stage 3: 4 password chars -> 8 output bytes (vpmullw/vpmulhw/vpslld/vpor, popcnt, xor, and, vpaddsb) ----
def output_bytes(buf, k, chars):
    w0 = chars[0] | (chars[1] << 8)
    w1 = chars[2] | (chars[3] << 8)
    q = (w0 * w0) | ((w1 * w1) << 32)
    q = (q + bin(q).count('1')) & (2**64 - 1)
    vb = q.to_bytes(8, 'little')
    out = []
    for j in range(8):
        t = (buf[8 * k + j] ^ vb[j]) & 0x7F
        out.append(max(-128, min(127, t + s8(C3[8 * k + j]))) & 0xFF)
    return bytes(out)


groups = []
for k in range(4):
    good = [bytes(ch) for ch in itertools.product(*cands[4 * k:4 * k + 4])
            if all(0x20 <= b <= 0x7e for b in output_bytes(C2, k, ch))]
    print(f'group {k}: {len(good)} candidates')
    groups.append(good)

lows = [a + b for a in groups[0] for b in groups[1]]
highs = [a + b for a in groups[2] for b in groups[3]]
open('lows.bin', 'wb').write(b''.join(lows))
open('highs.bin', 'wb').write(b''.join(highs))
print(f'{len(lows)} x {len(highs)} = {len(lows) * len(highs):,} pairs for brute.c')

# ---- stage 1: brute force the multiply/CRC chain in C ----
subprocess.run(['gcc', '-O3', '-march=native', '-o', 'brute', 'brute.c'], check=True,
               stderr=subprocess.DEVNULL)
res = subprocess.run(['./brute'], capture_output=True, text=True)
password = [l.split(': ', 1)[1] for l in res.stdout.splitlines() if l.startswith('FOUND')][0]
print('password:', password)

# ---- final: flag = stage 3 applied to the password (buffer == C2 once the checks pass) ----
pw = password.encode()
flag = b''.join(output_bytes(C2, k, pw[4 * k:4 * k + 4]) for k in range(4))
print('flag: CTFlearn{' + flag.decode() + '}')

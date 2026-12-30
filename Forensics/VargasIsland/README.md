## VargasIsland

The main idea finding the flag is to peel a chain of nested layers inside `VargasIslandCTFLearn.jpg`: reverse a decoy flag to get a DES password, DES-decrypt a comment to get the AES instructions, then find the real 48-byte ciphertext hidden after a fake EOI and AES-256-CBC decrypt it with an iv and key lifted from the bytes following one of the image's many SOS scan segments, all while ignoring the two decoy flags and the 256-byte decoy blob the author planted.

This is a kcbowhunter challenge (Forensics, Hard), so expect decoys and expect it to point you at the wrong artifact. The author even ships `Jpeg1.py`, a JPEG marker dumper, to get you started, and the whole solve is driven by instructions the author embedded in the file itself.

#### Step-1: Dump the JPEG structure

`VargasIslandCTFLearn.jpg` is 92923 bytes. Running the provided `Jpeg1.py` shows an APP0 (JFIF), four COM comment blocks, then a long run of progressive scans (ten SOS markers), and an EOI:

```
 2 0xfffe COM      20  {galFehTtoNsIsihT}nraelFTC                 (reversed decoy / password)
 3 0xfffe COM      51  base64 instructions + a second decoy flag
 4 0xfffe COM    1227  base64 "Salted__" DES-ECB blob
 5 0xfffe COM    2393  base64 256-byte blob  (DECOY payload)
...
22 0xffda SOS   41153  <- the scan whose bytes supply the real iv/key
...
29 0xffd9 EOI   92871  <- real end of image; 50 bytes are appended AFTER this
```

The four comments drive everything, but the real ciphertext is not in a comment. Two structural traps matter: there is a 256-byte decoy blob in COM3, and there are 50 bytes appended after the real EOI that are hidden behind a second, fake `FFD9`.

#### Step-2: Reverse COM0 to get the password

COM0 reads `{galFehTtoNsIsihT}nraelFTC`, which is a reversed string. Reversed it is `CTFlearn}ThisIsNotTheFlag{` (a decoy flag, with the braces landing in swapped positions because the whole `CTFlearn{...}` string was reversed). Stripping `CTFlearn` and both braces leaves the password used in the next step: `ThisIsNotTheFlag`.

#### Step-3: Read COM1 for the instructions

COM1 base64-decodes to the author's instructions plus a second decoy flag `CTFlearn{ThisIsNotTheFlagEither}`. The instructions say the third comment holds the important information and give the exact command to decrypt it:

```
openssl enc -d -des-ecb -in com2.enc -base64 -out com2.txt2 -pass pass:com0 -iter 256
where com0 is the text from the first comment block without CTFlearn{}
```

So COM2 is DES in ECB mode, base64-wrapped, with password `ThisIsNotTheFlag` and 256 PBKDF2 iterations.

#### Step-4: DES-ECB decrypt COM2 to get the AES instructions

COM2 base64-decodes to an OpenSSL `Salted__` blob. Decrypt it with the author's command. The only wrinkle is that DES-ECB lives in OpenSSL 3's legacy provider, so the command needs `-provider legacy -provider default` or it fails with an "unsupported" / "Error setting cipher DES-ECB" error. The decrypted text is an Echelon-themed note that states the final step: there is an encrypted payload in the jpeg, it is AES-256-CBC, and the iv and key come from the bytes following one of the SOS markers. The key detail: skip the first 16 bytes after the SOS marker to begin the iv, then the 32-byte AES key follows immediately after the iv, and you do not know which SOS data chunk was used, so try them all.

#### Step-5: Find the real ciphertext (not COM3)

COM3 is a 256-byte blob and looks like the obvious payload, but it is a decoy. The real ciphertext is the 50 bytes appended after the real EOI: 48 bytes of ciphertext (three AES blocks) followed by a fake `FFD9` that makes the trailing data look like a second end-of-image. Find the real EOI by walking the markers (the first `FFD9` after the last scan), take the bytes after it, and drop the trailing fake `FFD9` to get the 48-byte payload.

#### Step-6: Brute the SOS chunks to recover iv and key

For each of the ten SOS markers, take the bytes following the marker (starting right after the two-byte `FFDA`, which is the convention the author's own `Jpeg1.py` uses: it calls `ProcessScanData(data, offset+2)`), skip 16 bytes, then read iv = next 16 bytes and key = next 32 bytes. AES-256-CBC decrypt the 48-byte payload with each candidate. The SOS marker at offset `0xa0c1` is the one: its iv and key start at offset `0xa0d3` and decrypt the payload to the flag. Note the plaintext is padded to the 48-byte block boundary with CR (`0x0d`), not PKCS7, so decrypt with `-nopad` and look for `CTFlearn{` rather than relying on valid PKCS7 padding.

```
iv  = VargasIslandCTFLearn.jpg[0xa0d3 : 0xa0d3+16]
key = VargasIslandCTFLearn.jpg[0xa0d3+16 : 0xa0d3+48]
openssl enc -d -aes-256-cbc -K <key> -iv <iv> -nopad  ->  CTFlearn{BeautifulBritishColumbia}\r\r...
```

Vargas Island is in British Columbia, which is the flag.

#### Decoys and dead ends (planted on purpose)

None of these are the answer:

- `CTFlearn{ThisIsNotTheFlag}` is a decoy, hidden in COM0 as a reversed string (and it doubles as the DES password `ThisIsNotTheFlag`).
- `CTFlearn{ThisIsNotTheFlagEither}` is a decoy, in plaintext inside the base64 of COM1.
- The 256-byte blob in COM3 is a decoy payload. It is not the AES ciphertext; the real ciphertext is the 48 bytes appended after the real EOI.

#### Pitfalls and lessons (things I tried that did not work)

- DES-ECB fails on OpenSSL 3 without the legacy provider. The first decrypt attempt errored with "Error setting cipher DES-ECB"; adding `-provider legacy -provider default` fixed it. The algorithm was deprecated and moved out of the default provider.
- Chasing COM3 as the payload was the biggest time-sink. I assumed the 256-byte COM3 blob was the AES ciphertext and brute-forced every SOS marker against it (raw file bytes, both base offsets, every skip, and the de-stuffed entropy stream), plus a full-file contiguous iv+key sweep. All of it failed, because COM3 is a decoy. The real ciphertext is the 48 appended bytes.
- A trailing-data extraction bug hid the real payload. Using `rfind(FFD9)` to find the end of image landed on the fake `FFD9` at the very end, which made it look like there were zero bytes after the EOI. The real EOI is earlier (from the marker walk), and the 48-byte payload sits between the real EOI and the fake one. Always find the real EOI by walking markers, not by searching for the last `FFD9`.
- The appended bytes are the ciphertext, not the iv and key. Because the 48 appended bytes are exactly iv(16) plus key(32) in size, the natural first guess is to use them directly as iv and key. That produces garbage. They are the ciphertext; the iv and key come from the SOS data as the instructions say.
- The plaintext is CR-padded, not PKCS7. The flag is padded to 48 bytes with `0x0d` bytes, so a filter that keys on valid PKCS7 padding misses the correct key. Decrypt with `-nopad` and test for `CTFlearn{` or printable output instead.
- "Bytes following the SOS marker" starts right after the two-byte `FFDA`. The author's `Jpeg1.py` treats the scan as starting at `offset+2` (it calls `ProcessScanData(data, offset+2)`), so the skip-16 / iv-16 / key-32 window is measured from there, not from the end of the SOS header.

#### Solver

Save as `VargasIsland-Flag.py` and run `python3 VargasIsland-Flag.py VargasIslandCTFLearn.jpg`. It needs only `python3` and `openssl` (no third-party packages: both the DES and AES steps go through `openssl`, and DES uses the legacy provider).

```python
#!/usr/bin/env python3
"""
Challenge Workflow:
  1. COM0 is a reversed decoy flag: reverse it to read CTFlearn{ThisIsNotTheFlag};
     stripped of CTFlearn{} it is the string "ThisIsNotTheFlag", used as a password.
  2. COM1 (base64) holds instructions plus a second decoy CTFlearn{ThisIsNotTheFlagEither}.
     It says: decrypt the 3rd comment with
         openssl enc -d -des-ecb -in com2.enc -base64 -pass pass:<com0> -iter 256
  3. COM2 is an OpenSSL "Salted__" DES-ECB blob. Decrypting it with password
     "ThisIsNotTheFlag" yields the final instructions: the payload is AES-256-CBC,
     encrypted with an iv+key taken from the bytes following one of the JPEG SOS
     markers - skip the first 16 bytes after the marker, then iv = next 16 bytes,
     key = next 32 bytes. Which SOS chunk is unknown, so try them all.
  4. The actual ciphertext is NOT COM3 (a 256-byte decoy). It is a 48-byte payload
     appended after the real EOI and hidden behind a second, fake FFD9 marker.
  5. For each SOS marker, derive iv/key as above and AES-256-CBC decrypt the 48-byte
     payload. The correct SOS (marker at offset 0xa0c1) yields the flag. The plaintext
     is padded to the block boundary with CR (0x0d), not PKCS7.

Decoys planted in this challenge (do NOT submit):
  - CTFlearn{ThisIsNotTheFlag}        (COM0, reversed)
  - CTFlearn{ThisIsNotTheFlagEither}  (COM1)

Requirements: python3 and openssl. DES-ECB lives in OpenSSL 3's legacy provider, so
the script passes "-provider legacy -provider default" for the DES step. No third-party
Python packages (both DES and AES go through openssl).

Usage:
    python3 VargasIsland-Flag.py [path/to/VargasIslandCTFLearn.jpg]
"""

import sys
import os
import base64
import tempfile
import subprocess

JPG = sys.argv[1] if len(sys.argv) > 1 else "VargasIslandCTFLearn.jpg"


def walk_markers(data):
    """Return (com_payloads, sos_marker_offsets, eoi_offset) from the JPEG headers."""
    coms, sos = [], []
    i, n = 2, len(data)
    eoi = None
    while i + 2 <= n and data[i] == 0xFF:
        m = data[i + 1]
        if m == 0xD9:                      # EOI: real end of image
            eoi = i
            break
        if m == 0xDA:                      # SOS: record marker, skip entropy data
            sos.append(i)
            ls = (data[i + 2] << 8) | data[i + 3]
            j = i + 2 + ls
            while j < n - 1:
                if data[j] == 0xFF and not (data[j + 1] == 0x00 or 0xD0 <= data[j + 1] <= 0xD7):
                    break
                j += 1
            i = j
            continue
        ln = (data[i + 2] << 8) | data[i + 3]
        if m == 0xFE:                      # COM
            coms.append(data[i + 4 : i + 2 + ln])
        i += 2 + ln
    return coms, sos, eoi


def b64_clean(b):
    b = bytes(x for x in b if x not in (0x0A, 0x0D, 0x20))
    return base64.b64decode(b + b"=" * (-len(b) % 4))


def des_ecb_decrypt_openssl(b64_bytes, password):
    """Reproduce the author's: openssl enc -d -des-ecb -base64 -pass pass:<pw> -iter 256."""
    inp = tempfile.NamedTemporaryFile(delete=False)
    inp.write(b64_bytes)
    inp.close()
    try:
        proc = subprocess.run(
            ["openssl", "enc", "-d", "-des-ecb", "-base64", "-in", inp.name,
             "-pass", "pass:" + password, "-iter", "256",
             "-provider", "legacy", "-provider", "default"],
            capture_output=True)
        if proc.returncode != 0:
            raise RuntimeError("openssl: " + proc.stderr.decode("latin1").strip())
        return proc.stdout
    finally:
        os.unlink(inp.name)


def aes_cbc(ct, iv, key):
    """AES-256-CBC decrypt via openssl. -nopad because the plaintext is CR-padded."""
    inp = tempfile.NamedTemporaryFile(delete=False)
    inp.write(ct)
    inp.close()
    try:
        proc = subprocess.run(
            ["openssl", "enc", "-d", "-aes-256-cbc", "-K", key.hex(), "-iv", iv.hex(),
             "-in", inp.name, "-nopad"],
            capture_output=True)
        if proc.returncode != 0:
            raise RuntimeError("openssl: " + proc.stderr.decode("latin1").strip())
        return proc.stdout
    finally:
        os.unlink(inp.name)


def main():
    data = open(JPG, "rb").read()
    print("[*] %s: %d bytes" % (JPG, len(data)))
    coms, sos, eoi = walk_markers(data)
    print("[*] COM segments: %d  SOS markers: %d  real EOI at 0x%x" % (len(coms), len(sos), eoi))

    # 1. password from the reversed COM0 decoy (reversal swaps the braces, so strip
    #    "CTFlearn" and both braces separately rather than the literal "CTFlearn{}")
    com0 = coms[0].decode("latin1").strip()[::-1]  # -> CTFlearn}ThisIsNotTheFlag{
    password = com0.replace("CTFlearn", "").replace("{", "").replace("}", "").strip()
    print("[1] COM0 reversed = %r -> password = %r" % (com0, password))

    # 2. DES-ECB decrypt COM2 (the 3rd comment) to get the final instructions
    instructions = des_ecb_decrypt_openssl(coms[2], password).decode("latin1", "replace")
    print("[2] COM2 (DES-ECB) decrypted: %d bytes of instructions (states the SOS iv/key scheme)"
          % len(instructions.encode()))

    # 3. locate the real ciphertext: 48 bytes appended after the real EOI, before a fake FFD9
    tail = data[eoi + 2:]
    if tail.endswith(b"\xff\xd9"):
        tail = tail[:-2]
    payload = tail                                 # expect 48 bytes = 3 AES blocks
    print("[3] appended payload after real EOI: %d bytes (hidden behind a fake FFD9)" % len(payload))

    # 4. try each SOS: iv/key = bytes following the marker, skip 16, iv 16, key 32
    flag = None
    for off in sos:
        base = off + 2 + 16                        # skip FFDA (2) + 16 bytes
        iv = data[base : base + 16]
        key = data[base + 16 : base + 48]
        if len(key) < 32:
            continue
        pt = aes_cbc(payload, iv, key)
        if b"CTFlearn{" in pt:
            flag = pt.split(b"\n", 1)[0].decode("latin1")
            print("[4] SOS marker 0x%x -> iv/key at 0x%x decrypts the payload" % (off, base))
            break

    print()
    if flag:
        print("FLAG:", flag)
    else:
        print("No SOS marker produced the flag (check the payload extraction).")
    return flag


if __name__ == "__main__":
    main()
```

Finally the flag becomes: `CTFlearn{BeautifulBritishColumbia}`
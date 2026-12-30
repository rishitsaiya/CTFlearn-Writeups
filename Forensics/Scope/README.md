## Scope

The main idea finding the flag is to peel a chain of nested crypto layers hidden inside `Scope.jpg`: solve a linear system for an AES key that unlocks a story comment, lift a ZIP password out of a hidden JPEG application segment, de-XOR an RSA private key out of the image bytes themselves, then use that key to recover the AES IV and key that decrypt the real flag ciphertext, all while stepping around the decoy flags and the decoy `flag_enc` file the author planted to waste your time.

This is a kcbowhunter challenge (Forensics, Hard), so it is layered on purpose and it lies to you on purpose. Two things matter throughout: look at the whole JPEG structure rather than just its comments, and read raw bytes rather than filtered strings when it is time to copy the answer.

#### Step-1: Look at the whole JPEG, not just the comments

`Scope.jpg` is 32000 bytes. The obvious move is `exiftool -a -Comment Scope.jpg`, which yields six COM comment blocks, but those six comments are not the whole story. Dumping the full JPEG marker map (the challenge even ships the author's own `Jpeg1.py` to do exactly this) shows two non-standard application segments that `exiftool -Comment` hides:

```
 2 0xffe0 APP0      2  JFIF
 2 0xffe5 APP5     20  Canon EOS 40D Exif (R) GIMP 2.4.5:Fz5+24ww...IhBAO     <- real flag ciphertext
 3 0xffe7 APP7    129  Canon EOS 40D Exif Data Color Fusion Table (R):  ...   <- ZIP password (hidden)
 4..9  0xfffe COM        the six base64 comment blocks
17 0xffda SOS   8154  scan data
18 0xffd9 EOI  29441  end of image  -> a ZIP is appended after this
```

So the file has three places to look: the six COM comments, the APP5 segment (which holds the real flag ciphertext, base64 after `GIMP 2.4.5:`), the APP7 segment (which holds the ZIP password), and a ZIP appended after the EOI marker. Missing APP5 and APP7 is the single biggest trap in this challenge.

#### Step-2: Read the comments (decoys, instructions, and the equations)

Base64-decoding the six COM blocks gives: plaintext hints and a decoy flag, an instructions comment, an AES-CBC-256 ciphertext comment (the story), a pointer to the openssl RSA wiki, the RSA public key PEM, and a ZIP containing the author's helper scripts `Jpeg1.py` and `ExtractBytes.py`. The instructions comment states two equations and how to turn their solution into an AES key:

```
3x + 7y  = 0x90bb012ee
11x + 17y = 0x18ad30fa56
iv  = sha256(x)   (big-endian raw bytes of x, take 16 bytes - the IV is NOT 256 bits)
key = sha256(y)   (big-endian raw bytes of y)
```

#### Step-3: Solve the linear system to derive the "meta" AES key

Solving the two-by-two system (the `numpy.linalg.solve` hint works, or integer Cramer's rule) gives two recognisable hex constants:

```
x = 0xbaadc0de
y = 0xfaceb00c
iv  = sha256(be(0xbaadc0de))[:16] = 8c8077f221154c5e58ef19e399291f59
key = sha256(be(0xfaceb00c))      = 93c4e171dd046d2cfbb15e0229a1fea9ae20a14e6c6d479f6636ea45fb4b38a8
```

#### Step-4: Decrypt the story comment to learn the rest of the chain

Using that IV and key, AES-256-CBC decrypt the story comment. It is a Treadstone-themed note that spells out every remaining step in plain English: Jason's RSA private key is XOR-encrypted using the scope jpeg as a one-time pad (with an unknown start offset), there is also an AES key hidden in the jpg, the flag itself is AES-CBC-256, and that flag's AES key is encrypted with the RSA public key. In short: find the private key, use it to decrypt the flag's AES key, use that to decrypt the flag. Note that the story never says the flag ciphertext is 29 bytes; assuming the `flag_enc` file is the flag is the trap it sets up.

#### Step-5: Recover the ZIP password from the hidden APP7 segment

The password is not in any comment and brute force does not find it. It is sitting in the APP7 "Color Fusion Table" segment, encoded as a three-channel byte interleave (like R, G, B planes) where only one channel carries data and the other two are filler. Take every third byte of the payload starting at offset 2 and it reads cleanly:

```
payload[2::3] = "Pwd: NickyParsons"
```

So the ZIP password is `NickyParsons`, with no space. This also resolves the decoy teaser "she is standing right next to you": Nicky Parsons is Julia Stiles' character in the Bourne films.

#### Step-6: Carve and open the appended ZIP

Carve the ZIP that begins at the first `PK\x03\x04` after the EOI (offset 29443, 2555 bytes) and open it with `NickyParsons`. It holds three ZipCrypto Store members:

```
Jason-key.pem.xor   1704 bytes   the RSA private key XOR'd with the jpeg
flagivkey.enc        256 bytes   one RSA-2048 block: the flag's AES iv+key, RSA-encrypted
flag_enc              29 bytes   DECOY - plain ASCII "Canon 40D is the best camera"
```

#### Step-7: Rebuild the RSA private key by de-XOR against the image

`Jason-key.pem.xor` is the PEM private key XOR'd byte-for-byte with a slice of the jpeg used as a one-time pad. The start offset is unknown, so brute it: slide the XOR file along the jpeg and keep the offset where the result begins with a PEM header. The match is at offset 8218, and the header is `-----BEGIN PRIVATE KEY-----` (PKCS#8), giving a valid `Jason-key.pem` that passes `openssl rsa -check`.

#### Step-8: RSA-decrypt the flag's AES iv+key

Decrypt `flagivkey.enc` with the recovered private key. PKCS#1 v1.5 padding is the one that works (OAEP fails), and it returns a 48-byte blob that is the flag's IV and key:

```
blob = 867d71aed09798300c37ffe9cc92de9a 84076f70a4d983ebda0b71b626566909368db504020fabe83e9a0ae78b7651f7
iv  = 867d71aed09798300c37ffe9cc92de9a                                  (first 16 bytes)
key = 84076f70a4d983ebda0b71b626566909368db504020fabe83e9a0ae78b7651f7  (next 32 bytes)
```

#### Step-9: AES-256-CBC decrypt the real flag ciphertext

The real ciphertext is the base64 blob from the APP5 segment (after `GIMP 2.4.5:`), which is 48 bytes and therefore block-aligned, exactly what AES-CBC output must be. It is NOT `flag_enc`. Decrypt it with the IV and key from Step-8:

```
ciphertext (b64) = Fz5+24wwFn5qde5Ay+Zk1Uk1/xD7BXxx0frsQksB2bxj1NQl49iiDisc77qIhBAO
openssl enc -d -aes-256-cbc -K <key> -iv <iv>  ->  CTFlearn{Jas0n_B0urne.Matt_Damon}\n
```

The decryption has valid PKCS7 padding and readable content, which is the real confirmation that the key is correct (a wrong key essentially never produces valid padding).

#### Decoys and dead ends (planted on purpose)

The challenge warns in a plaintext comment that there are fake flags and decoy payloads, and it means it. None of these are the answer:

- `CTFlearn{Jason_Bourne_Nixa_Missouri}` is a decoy, sitting in plaintext in the image metadata (readable with `strings`).
- `CTFlearn{Its_easy_she_is_standing_right_next_to_you}` is a decoy, sitting in plaintext next to the RSA public key.
- `flag_enc` (the 29-byte file inside the ZIP) is a decoy payload: it decodes to the plain ASCII string `Canon 40D is the best camera`, not ciphertext. The real flag ciphertext is the APP5 GIMP blob.

#### Pitfalls and lessons (things I tried that did not work)

- Chasing `flag_enc` as the flag ciphertext was the biggest time-sink. Because it is 29 bytes (not a multiple of 16) it cannot be AES-CBC output, so I burned a lot of effort trying stream modes (CTR, CFB, OFB, CFB8) and GCM on it, in every IV/key split. All of it was doomed: the story says the flag is AES CBC 256, and CBC output has to be block-aligned. The block-aligned 48-byte APP5 blob was the real target all along.
- Brute-forcing the ZIP password was a dead end. rockyou (about 14.3 million words), roughly 600 theme-word mutations, and exact-string guesses (the IV, the key, hex constants, Bourne and Treadstone terms) all failed. The password was never guessable; it was encoded in the APP7 segment that `exiftool -Comment` does not show. The fix was to dump the full marker map and read APP5/APP7.
- The bkcrack known-plaintext attack keyed on the PEM header was wrong and provably so. `Jason-key.pem.xor` is the PEM already XOR'd with the jpeg, so it does not begin with `-----BEGIN`; the PEM header only appears after de-XOR. None of the three ZipCrypto entries have any known plaintext (they are XOR output, an RSA block, and AES output), so there was no valid bkcrack entry point.
- The password had no space. `Nicky Parsons` and `Nicky_Parsons` both failed; the encoded string is literally `NickyParsons`.
- The author's helper scripts looked like they would contain the password, but `Jpeg1.py` is just a marker dumper and `ExtractBytes.py` is just a raw byte carver. They give method, not secrets. The one useful detail is that `ExtractBytes.py` writes `data[offset:offset+length-1]` (an off-by-one), which confirms the XOR pad is carved straight out of the jpeg.
- Reading the flag off a filtered string caused a wrong submission. The decrypted plaintext is `CTFlearn{Jas0n_B0urne.Matt_Damon}\n`, and an ASCII filter that renders both non-printable bytes and a literal period as `.` made the internal separator look ambiguous. I first submitted it with an underscore (`..._Matt_Damon}`), which was rejected. The separators are mixed: an underscore after `Jas0n` (byte 0x5f) and a period after `B0urne` (byte 0x2e). Always read the raw bytes (hex or `repr`) before copying the flag.

#### Solver

Save as `Scope-Flag.py` and run `python3 Scope-Flag.py Scope.jpg`. It needs only `python3` and `openssl` (no third-party packages: RSA and AES go through `openssl`, ZipCrypto through the stdlib `zipfile`).

```python
#!/usr/bin/env python3
"""
Workflow:

  1. Derive a "meta" AES key from a 2x2 linear system planted in the JPEG
     comments, and use it to AES-256-CBC decrypt the story comment. The story
     is narrative only: it tells you the RSA private key is XOR-encrypted with
     the jpeg as a one-time pad, that an AES key is hidden in the jpg, and that
     the flag is AES-CBC-256 with that key (the key being RSA-encrypted).
  2. Read the ZIP password out of a hidden APP7 "Color Fusion Table" segment.
     exiftool -Comment never shows it; it is a 3-channel byte interleave whose
     channel 2 (payload[2::3]) spells "Pwd: NickyParsons".
  3. Carve the ZIP that is appended to the file after the JPEG EOI marker and
     extract its three ZipCrypto members with the password NickyParsons:
     Jason-key.pem.xor (1704B), flagivkey.enc (256B), flag_enc (29B).
  4. Rebuild the RSA private key by XOR-ing Jason-key.pem.xor against the jpeg
     bytes used as a one-time pad. The correct start offset is the one where
     the result begins with the PEM header "-----BEGIN PRIVATE KEY-----".
  5. RSA-decrypt flagivkey.enc with that private key (PKCS#1 v1.5) to recover a
     48-byte blob = 16-byte IV + 32-byte AES key.
  6. AES-256-CBC decrypt the REAL flag ciphertext with that IV and key. The
     real ciphertext is the base64 blob in the APP5 "GIMP 2.4.5:" segment, NOT
     the file flag_enc (flag_enc is a decoy: it is plain ASCII "Canon 40D is
     the best camera" and is 29 bytes, which cannot be AES-CBC block output).

Decoys deliberately planted in this challenge (do NOT submit these):
  - CTFlearn{Jason_Bourne_Nixa_Missouri}                 (plaintext in metadata)
  - CTFlearn{Its_easy_she_is_standing_right_next_to_you} (plaintext by the pubkey)
  - flag_enc -> "Canon 40D is the best camera"            (decoy file in the ZIP)

Requirements: python3 and openssl on PATH. No third-party Python packages
(RSA and AES are done through openssl, ZipCrypto through the stdlib zipfile).

Usage:
    python3 Scope-Flag.py [path/to/Scope.jpg]     # defaults to ./Scope.jpg
"""

import sys
import os
import io
import base64
import hashlib
import subprocess
import tempfile
import zipfile

JPG_PATH = sys.argv[1] if len(sys.argv) > 1 else "Scope.jpg"

APP5_LABEL = b"GIMP 2.4.5:"      # the real flag ciphertext follows this
APP7_LABEL = b"Table (R):  "     # the ZIP password follows this (two trailing spaces)
PEM_HEADER = b"-----BEGIN PRIVATE KEY-----"


def run_openssl(args, stdin_file=None):
    """Run openssl with the given args; return stdout bytes or raise."""
    proc = subprocess.run(["openssl"] + args, capture_output=True)
    if proc.returncode != 0:
        raise RuntimeError("openssl " + " ".join(args) + ": " + proc.stderr.decode("latin1").strip())
    return proc.stdout


def tmp_with(data, suffix=""):
    """Write bytes to a NamedTemporaryFile and return its path (caller unlinks)."""
    fh = tempfile.NamedTemporaryFile(delete=False, suffix=suffix)
    fh.write(data)
    fh.close()
    return fh.name


def aes_cbc_decrypt(ciphertext, key, iv, strip_pad=True):
    """AES-256-CBC decrypt via openssl. strip_pad removes PKCS7 padding."""
    ct_path = tmp_with(ciphertext)
    try:
        args = ["enc", "-d", "-aes-256-cbc", "-K", key.hex(), "-iv", iv.hex(), "-in", ct_path]
        if not strip_pad:
            args.append("-nopad")
        return run_openssl(args)
    finally:
        os.unlink(ct_path)


def rsa_decrypt_pkcs1(ciphertext, pem_bytes):
    """RSA decrypt (PKCS#1 v1.5) via openssl pkeyutl."""
    key_path = tmp_with(pem_bytes, ".pem")
    ct_path = tmp_with(ciphertext)
    try:
        return run_openssl(["pkeyutl", "-decrypt", "-inkey", key_path,
                            "-in", ct_path, "-pkeyopt", "rsa_padding_mode:pkcs1"])
    finally:
        os.unlink(key_path)
        os.unlink(ct_path)


def jpeg_marker_segments(data):
    """
    Walk the JPEG headers before the scan. Return:
      segs: {marker_byte: first payload bytes}
      comments: list of all COM (0xFE) payloads, in order
    """
    segs = {}
    comments = []
    i = 2  # skip SOI (0xFFD8)
    n = len(data)
    while i + 4 <= n and data[i] == 0xFF:
        marker = data[i + 1]
        if marker in (0xDA, 0xD9):  # SOS or EOI -> headers end
            break
        length = (data[i + 2] << 8) | data[i + 3]
        payload = data[i + 4 : i + 2 + length]
        if marker == 0xFE:
            comments.append(payload)
        segs.setdefault(marker, payload)
        i += 2 + length
    return segs, comments


def solve_linear_system():
    """Reproduce the meta AES key from the two comment equations."""
    # 3x + 7y = 0x90bb012ee ; 11x + 17y = 0x18ad30fa56  (integer Cramer's rule)
    a1, b1, c1 = 3, 7, 0x90BB012EE
    a2, b2, c2 = 11, 17, 0x18AD30FA56
    det = a1 * b2 - b1 * a2
    x = (c1 * b2 - b1 * c2) // det
    y = (a1 * c2 - c1 * a2) // det
    to_be = lambda v: v.to_bytes((v.bit_length() + 7) // 8, "big")
    meta_iv = hashlib.sha256(to_be(x)).digest()[:16]   # IV is 16 bytes, not 32
    meta_key = hashlib.sha256(to_be(y)).digest()
    return x, y, meta_iv, meta_key


def find_story(comments, meta_key, meta_iv):
    """Return the decrypted story text, or None if not located."""
    for c in comments:
        raw = c.replace(b".", b"").replace(b"\x00", b"").strip()
        try:
            dec = base64.b64decode(raw + b"=" * (-len(raw) % 4))
        except Exception:
            continue
        if len(dec) < 64 or len(dec) % 16 or dec[:2] in (b"PK", b"--"):
            continue
        try:
            pt = aes_cbc_decrypt(dec, meta_key, meta_iv)
        except RuntimeError:
            continue
        if pt and sum(32 <= b < 127 or b in (9, 10, 13) for b in pt) > 0.9 * len(pt):
            return pt.decode("latin1")
    return None


def carve_appended_zip(data):
    """Return the raw ZIP appended after the JPEG EOI."""
    start = data.find(b"PK\x03\x04")
    eocd = data.rfind(b"PK\x05\x06")
    if start < 0 or eocd < 0:
        raise RuntimeError("no appended ZIP found in the jpeg")
    comment_len = int.from_bytes(data[eocd + 20 : eocd + 22], "little")
    return data[start : eocd + 22 + comment_len]


def dexor_private_key(xor_blob, jpg):
    """XOR xor_blob against jpg at the offset that yields the PEM header."""
    need = len(PEM_HEADER)
    for off in range(len(jpg) - len(xor_blob) + 1):
        if bytes(xor_blob[i] ^ jpg[off + i] for i in range(need)) == PEM_HEADER:
            pem = bytes(xor_blob[i] ^ jpg[off + i] for i in range(len(xor_blob)))
            return off, pem
    raise RuntimeError("no jpeg offset reproduced the PEM header")


def main():
    jpg = open(JPG_PATH, "rb").read()
    print("[*] %s: %d bytes" % (JPG_PATH, len(jpg)))
    segs, comments = jpeg_marker_segments(jpg)

    # --- 1. meta key + story (narrative; non-fatal if the comment is absent) ---
    x, y, meta_iv, meta_key = solve_linear_system()
    print("[1] linear system  -> x=0x%x y=0x%x" % (x, y))
    print("    meta iv  = %s" % meta_iv.hex())
    print("    meta key = %s" % meta_key.hex())
    story = find_story(comments, meta_key, meta_iv)
    if story:
        print("[1] story comment decrypted (%d bytes); it states the XOR/RSA/AES chain" % len(story.encode()))
    else:
        print("[1] story comment not located (non-fatal); continuing with the artifacts")

    # --- 2. ZIP password from the hidden APP7 "Color Fusion Table" segment ---
    app7 = segs.get(0xE7)
    if app7 is None or APP7_LABEL not in app7:
        raise RuntimeError("APP7 color-fusion segment not found")
    interleave = app7.split(APP7_LABEL, 1)[1]
    channel2 = interleave[2::3]                       # b"Pwd: NickyParsons"
    password = channel2.split(b": ", 1)[1].decode()   # "NickyParsons"
    print("[2] APP7 channel 2 = %r -> ZIP password = %r" % (channel2, password))

    # --- 3. carve the appended ZIP and extract its three members ---
    zip_bytes = carve_appended_zip(jpg)
    print("[3] appended ZIP carved: %d bytes" % len(zip_bytes))
    zf = zipfile.ZipFile(io.BytesIO(zip_bytes))
    pwd = password.encode()
    try:
        xor_blob = zf.read("Jason-key.pem.xor", pwd=pwd)
        flagivkey = zf.read("flagivkey.enc", pwd=pwd)
        decoy = zf.read("flag_enc", pwd=pwd)
    except RuntimeError as exc:
        raise RuntimeError("zipfile could not decrypt (%s); alternative: 7z x -p%s hidden.zip" % (exc, password))
    print("    Jason-key.pem.xor=%dB  flagivkey.enc=%dB  flag_enc(decoy)=%r"
          % (len(xor_blob), len(flagivkey), decoy))

    # --- 4. rebuild the RSA private key by de-XOR against the jpeg pad ---
    off, pem = dexor_private_key(xor_blob, jpg)
    print("[4] de-XOR offset into jpeg = %d (0x%x); PEM header recovered" % (off, off))

    # --- 5. RSA-decrypt the IV+key blob (PKCS#1 v1.5) ---
    blob = rsa_decrypt_pkcs1(flagivkey, pem)
    if len(blob) != 48:
        raise RuntimeError("expected a 48-byte iv+key blob, got %d bytes" % len(blob))
    iv, key = blob[:16], blob[16:48]
    print("[5] RSA -> iv =%s" % iv.hex())
    print("           key=%s" % key.hex())

    # --- 6. AES-256-CBC decrypt the REAL flag ciphertext (APP5 blob) ---
    app5 = segs.get(0xE5)
    if app5 is None or APP5_LABEL not in app5:
        raise RuntimeError("APP5 GIMP segment not found")
    flag_ct = base64.b64decode(app5.split(APP5_LABEL, 1)[1].strip())
    print("[6] APP5 flag ciphertext: %d bytes (block-aligned)" % len(flag_ct))
    flag = aes_cbc_decrypt(flag_ct, key, iv).rstrip(b"\n").decode()

    print()
    print("FLAG:", flag)
    return flag


if __name__ == "__main__":
    main()
```

Finally the flag becomes: `CTFlearn{Jas0n_B0urne.Matt_Damon}`
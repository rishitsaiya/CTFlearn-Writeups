## Old times

The main idea is to use the player names in the vault to decode the secrets stored alongside them. The plugin tells us how each name is used, so we can recover the flag without running a game client or a server.

#### Step-1

We are given [`addons.zip`](./addons.zip). I listed the files in the archive to see what the server had saved.

```console
$ unzip -Z1 addons.zip | grep -v '/$'
addons/amxmodx/data/vault/store.vault
addons/amxmodx/plugins/secret_store.amxx
```

This is the AMX Mod X directory structure used by Half-Life and Counter-Strike 1.6 servers. `secret_store.amxx` is the compiled Pawn plugin and `store.vault` is the nVault file where it saved the players' secrets.

#### Step-2

I looked at the header and the first record in `store.vault`.

```console
$ unzip -p addons.zip addons/amxmodx/data/vault/store.vault | xxd -g1 -l 54
00000000: 54 4c 56 6e 00 02 08 00 00 00 a4 45 05 63 07 1e  TLVn.......E.c..
00000010: 00 44 65 66 75 73 65 72 64 35 61 37 32 35 38 34  .Defuserd5a72584
00000020: 64 35 64 35 66 32 61 34 38 34 38 34 63 34 66 35  d5d5f2a48484c4f5
00000030: 62 34 62 35 61 36                                b4b5a6
```

The first four bytes spell `TLVn`, the nVault signature. The next two bytes hold the version. At offset `0x06`, the little-endian value `08 00 00 00` tells us there are eight records.

The first record starts at offset `0x0a`. The text on the right reads `Defuserd5a72584...` with no separator. The two length fields tell us where the name ends and the stored value begins.

| Field | Size | First record |
| --- | --- | --- |
| Timestamp | 4 bytes | `a4 45 05 63` |
| Name length | 1 byte | `07` = 7 bytes |
| Value length | 2 bytes | `1e 00` = 30 bytes |
| Name | 7 bytes | `Defuser` |
| Value | 30 bytes | `d5a72584d5d5f2a48484c4f5b4b5a6` |

The first record takes up `4 + 1 + 2 + 7 + 30 = 44` bytes. Adding the 10-byte file header puts the second record at offset `54`. I repeated this for each record using its own name and value lengths.

#### Step-3

I opened `secret_store.amxx` to find out how the plugin generated those hex strings. The file starts with `XXMA`, the signature of the AMXX wrapper. This version 3 wrapper contains one 32-bit plugin.

Decompressing the zlib stream at offset `0x18` gave me a 9,323-byte AMX binary with the signature `0xF1E0`. I used `cod` and `dat` in `AMX_HEADER` to locate the code and data sections.

The string `Your encoded secret is: %s` led me to the code that displays the stored value. To see how the plugin writes it, I followed `encode_secret()` and `bytes_to_str()` up to the call to `nvault_set()`.

The plugin registers a server variable with `register_cvar("secret_random_value", "11")`. Since `get_cvar_num()` reads it as an integer, I used the default value `K = 11` for all eight records.

#### Step-4

`encode_secret()` makes three passes over the secret. The first pass uses the name from the current record. The third uses the same `K` for every player.

| Pass | What the plugin does | How we undo it |
| --- | --- | --- |
| 1 | XORs each byte at index `i` with `name[i % len(name)]`. | Repeat the XOR with the same player name. |
| 2 | Swaps adjacent bytes in pairs. | Swap each pair back, leaving an odd final byte in place. |
| 3 | XORs the low four bits with `11` and the high four bits with `(~11 & 0xf) = 4`, then exchanges the two halves. | Map each output byte back to its input using a table of all 256 byte values. |

`bytes_to_str()` formats each byte with `%02x`, so the 30 hex digits stored for `Defuser` give us 15 bytes. To undo the passes in reverse order, I looked up each byte in the table, swapped seven pairs and left the fifteenth byte in place. I then XORed all 15 bytes with the repeating name `Defuser` and got `useless feature`.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to decode all eight records using the Python 3 standard library. It reads the extracted `store.vault` if present and otherwise reads it directly from `addons.zip`.

```python
#!/usr/bin/env python3
import struct
from pathlib import Path
from zipfile import ZipFile

VAULT = "addons/amxmodx/data/vault/store.vault"
K = 11  # Default value of secret_random_value


def read_vault():
    folder = Path(__file__).resolve().parent
    path = folder / VAULT
    if path.is_file():
        return path.read_bytes()
    with ZipFile(folder / "addons.zip") as archive:
        return archive.read(VAULT)


def parse_nvault(data):
    if data[:4] != b"TLVn":
        raise ValueError("Invalid nvault signature")

    count = struct.unpack_from("<I", data, 6)[0]
    offset = 10
    header = struct.Struct("<4xBH")  # Skip timestamp, read name and value lengths.
    for _ in range(count):
        name_len, value_len = header.unpack_from(data, offset)
        offset += header.size
        name = data[offset:offset + name_len].decode("latin1")
        offset += name_len
        value = data[offset:offset + value_len].decode("ascii")
        offset += value_len
        yield name, value


def pass3(b):
    low, high = b & 0xf, b >> 4
    return ((low ^ K) & 0xf) << 4 | (high ^ (~K & 0xf))


INVERSE = {pass3(b): b for b in range(256)}


def decode(hexval, name):
    # Undo the nibble mapping, then swap each complete pair back.
    data = bytearray(INVERSE[b] for b in bytes.fromhex(hexval))

    for i in range(0, len(data) - 1, 2):
        data[i], data[i + 1] = data[i + 1], data[i]

    # Each record uses its own player name.
    key = name.encode("latin1")
    return bytes(b ^ key[i % len(key)] for i, b in enumerate(data)).decode("latin1")


if __name__ == "__main__":
    for name, hexval in parse_nvault(read_vault()):
        secret = decode(hexval, name)
        marker = " [FLAG]" if secret.startswith("CTFlearn{") else ""
        print(f"{name} -> {secret}{marker}")
```

#### Step-6

Running the script gives us all eight secrets. Only the entry for `Player` starts with `CTFlearn{`.

```console
$ python3 exploit.py
Defuser -> useless feature
Pwner -> this is not a pwn category
Samurai -> what is it
Deadeye -> what am I supposed to store here?
Smurf -> noobs
Sniper -> asdfasdfasdf
Player -> CTFlearn{g00d_0ld_c0un73r_57r1k3} [FLAG]
Rivit -> admin1337
```
## APK Login Cracking
The main idea finding the flag is unpacking an APK Protector packed app with Frida, then decrypting the obfuscated login strings which are AES encrypted.

#### Step-1:
After I downloaded `myapps.apk`, I checked it with `unzip -l` and `file`. It has `classes.dex`, `assets/libjiagu.so`, and two files `assets/dex/classes-v1.bin` and `classes-v2.bin`. The strings in `classes.dex` show `com.mcal.apkprotector.ProxyApplication`, so the app is packed with APK Protector. The real code, including `LoginActivity`, is in the two encrypted `.bin` files, which are only decrypted in memory at runtime by the native `libjiagu.so`.

#### Step-2:
As the decryption key is inside a packed native library, static extraction is hard. So I ran the app and dumped the decrypted dex from memory.

- Created an ARM64 Android emulator (Google APIs image) and installed the apk.
- Pushed `frida-server` matching my Frida version and started it.
- Dumped the dex of the running app:

```
frida-ps -U | grep -i risecid         # find the PID (process name is "myapps")
frida-dexdump -U -o dump_risecid -p <PID>
```

This wrote the real dex files to `dump_risecid/`.

#### Step-3:
I decompiled the dump with `jadx` and found `com.risecid.app.LoginActivity`. The login check is a simple string compare, and on success it opens `MainActivity` which shows the flag:

```java
// LoginActivity
if (string.equals(C0015.m2270WxyrUUuBMR())          // username
 && string2.equals(C0015.m2268SNBhRhfviE())) {      // password
    startActivity(new Intent(this, MainActivity.class));
}

// MainActivity
this.flag.setText(C0015.m2276aLBksZlCXo());          // the flag
```

All the real strings (username, password, flag) are hidden behind a string obfuscator (its files are named `BYDecoder.java` and `MethodPool.java`). Each value comes from its own method, so nothing is in plain text.

#### Step-4:
Looking at those methods in the dump (`classes12.dex`), the scheme is AES. Each method loads a 16 character key and an encrypted hex string (stored in a static field), and passes them to a decrypt function that does AES:

```
key        -> used directly as 16 ASCII bytes (AES-128)
ciphertext -> hex decoded
Cipher.getInstance("AES")   // this is AES/ECB/PKCS5Padding in Java
```

Reading the static field values and the keys from the dump, the three values I needed are:

| Value | Ciphertext (hex) | Key |
| --- | --- | --- |
| username | `f1637b9e89bdb4519049ba8d0c6f37ea` | `ca4b9138972b6d90` |
| password | `014ec42835269d04b2a57153754e4fcb` | `bda89b2bc9fa65b5` |
| flag | `111d7e7b85a802ceace27e4857f8439cfd3f801fa1f7fc9ff4e55f4a39c6ea4e` | `c3eafe12d74fecb4` |

#### Step-5:
So I wrote this `APK_Login_Cracking-Flag.py` script to decrypt them (it has a small AES built in, so it needs nothing installed):

```py
# three (ciphertext, key) pairs read from classes12.dex, AES-128/ECB/PKCS5
username = aes_decrypt("f1637b9e89bdb4519049ba8d0c6f37ea", "ca4b9138972b6d90")
password = aes_decrypt("014ec42835269d04b2a57153754e4fcb", "bda89b2bc9fa65b5")
flag     = aes_decrypt("111d7e7b85a802ceace27e4857f8439cfd3f801fa1f7fc9ff4e55f4a39c6ea4e", "c3eafe12d74fecb4")
```

#### Step-6:
When we execute this script by `python3 APK_Login_Cracking-Flag.py`, we get the flag.

Output:

```
Username: risecid
Password: fields
Flag: CTFlearn{7h4nk5Br00}
```

The username is `risecid`, which is the author's name, so the decryption is correct.

#### Step-7:
To verify it, I entered the username `risecid` and password `fields` in the app on the emulator and tapped LOGIN. The main screen opened and showed the same flag.

#### Step-8:
Finally the flag becomes:
`CTFlearn{7h4nk5Br00}`
## CTF 6502

The main idea is to restore the missing `EOR` instruction in the 6502 program and read the flag it writes to memory starting at `0x0040`.

#### Step-1

We are given [`Program.cs`](./Program.cs), which contains both a 6502 emulator and the program it runs. I started with `Main` to see where the emulator loads the data and starts executing instructions.

```console
$ grep -nE 'Array.Copy|PC = 0x80|while \(cpu.PC' Program.cs
48:            Array.Copy(flag, 0, ram, 0, flag.Length);
51:            Array.Copy(program, 0, ram, 0x0080, program.Length);
56:                PC = 0x80
59:            while (cpu.PC != (0x80 + program.Length)) {
```

The input starts at `0x0000` and the program starts at `0x0080`. I checked the byte array for the instruction that writes to `0x0040`.

```console
$ sed -n '22,35p' Program.cs
        static readonly byte[] program = {
            0xa2, 0x00,                 // LDX #$00
            0xb5, 0x00,                 // LDA $00,X
            0x00, 0x00,
            0x95, 0x40,                 // STA $40,X
            0xe8,                       // INX
            0xe0, (byte)flag.Length,    // CPX #${flag.Length}
            0xd0, 0xf5,                 // BNE $0604
            0xa9, 0xff                  // LDA #$ff
        };

        public static byte OPCODE_0x49(byte value, byte accumulator) {
            return 0xFF;
        }
```

`LDA $00,X` loads the byte at index `X` into the accumulator. `STA $40,X` writes the accumulator to the same index in the output. The two bytes between them are both `0x00`, which this emulator treats as two `NOP` instructions. That explains why the output is just a copy of the input.

#### Step-2

The challenge points us to `OPCODE_0x49`. The helper above always returns `0xFF`, so I checked how the emulator calls it.

```console
$ sed -n '216,222p' Program.cs
        [OpCodeDefinition(Name = nameof(OPCODE_0x49), Code = 0x49, Length = 2, AddressingMode = AddressingMode.Immediate, Description = "")]
        public void OPCODE_0x49() {
            AR = Program.OPCODE_0x49(Value, AR);

            SR.SetNegative(AR);
            SR.SetZero(AR);
        }
```

On the 6502, opcode `0x49` is `EOR` with immediate addressing. It takes the next byte in the program and XORs it with the accumulator. The emulator already updates the negative and zero flags, so the C# helper only needs to return the result.

```csharp
public static byte OPCODE_0x49(byte value, byte accumulator) {
    return (byte)(accumulator ^ value);
}
```

#### Step-3

The opcode fills the first missing byte. To find the second byte, I compared the start of the `flag` array with the expected prefix `CTFlearn{`.

```console
$ sed -n '14,16p' Program.cs
        static readonly byte[] flag = {
            0x4B,0x5C,0x4E,0x64,0x6D,0x69,0x7A,0x66,
            0x73,0x60,0x38,0x65,0x3B,0x57,0x6B,0x38,
```

The first input byte is `0x4B` and the ASCII value of `C` is `0x43`. Since `0x4B ^ 0x43 = 0x08`, I checked whether the same operand worked for all nine characters.

```console
$ python3 -c 'print([hex(b ^ c) for b, c in zip(bytes.fromhex("4b 5c 4e 64 6d 69 7a 66 73"), b"CTFlearn{")])'
['0x8', '0x8', '0x8', '0x8', '0x8', '0x8', '0x8', '0x8', '0x8']
```

Every character gives `0x08`. The two bytes at `program[4]` and `program[5]` therefore become `0x49, 0x08`, which is `EOR #$08`.

#### Step-4

I counted 34 bytes in `flag`, so `(byte)flag.Length` becomes `0x22`. With the missing instruction in place, I mapped the program starting at `0x0080`.

```text
Address  Bytes  Instruction
$0080    A2 00  LDX #$00
$0082    B5 00  LDA $00,X
$0084    49 08  EOR #$08
$0086    95 40  STA $40,X
$0088    E8     INX
$0089    E0 22  CPX #$22
$008B    D0 F5  BNE $0082
$008D    A9 FF  LDA #$FF
```

The source comment says `BNE $0604`. I checked the actual branch because it needs to return to the load at `$0082`. After reading `D0 F5`, the program counter is `0x008D`. The signed offset `0xF5` is `245 - 256 = -11`, so the target is `0x008D - 11 = 0x0082`. The branch bytes are already correct.

Each pass writes one byte and increments `X`. When `X` reaches 34, `CPX` sets the zero flag and `BNE` falls through. The final `LDA #$FF` changes the accumulator but leaves the output in RAM intact.

#### Step-5

I wrote [`exploit.py`](./exploit.py) to read both arrays from `Program.cs`, replace the two placeholder bytes in memory and run the eight instructions used by this program. The script uses only the Python 3 standard library and leaves the C# file unchanged.

```python
#!/usr/bin/env python3
import re
from pathlib import Path


def read_array(source, name, flag_length=0):
    body = source.split(f"byte[] {name} = {{", 1)[1].split("};", 1)[0]
    body = re.sub(r"//.*", "", body)
    body = body.replace("(byte)flag.Length", str(flag_length))
    return bytearray(int(item, 0) for item in body.split(",") if item.strip())


def load_program():
    source = Path(__file__).with_name("Program.cs").read_text(encoding="utf-8-sig")
    flag = read_array(source, "flag")
    program = read_array(source, "program", len(flag))

    # Restore EOR #$08 between LDA $00,X and STA $40,X.
    program[4:6] = b"\x49\x08"
    return flag, program


def run(flag, program):
    ram = bytearray(0xb0)
    ram[:len(flag)] = flag
    ram[0x80:0x80 + len(program)] = program
    pc = 0x80
    a = x = 0
    zero = False

    def fetch():
        nonlocal pc
        value = ram[pc]
        pc += 1
        return value

    # Only CPX's zero flag is used by the branch in this program.
    while pc != 0x80 + len(program):
        opcode = fetch()
        if opcode == 0xa2:      # LDX immediate
            x = fetch()
        elif opcode == 0xb5:    # LDA zero page,X
            a = ram[(fetch() + x) & 0xff]
        elif opcode == 0x49:    # EOR immediate
            a ^= fetch()
        elif opcode == 0x95:    # STA zero page,X
            ram[(fetch() + x) & 0xff] = a
        elif opcode == 0xe8:    # INX
            x = (x + 1) & 0xff
        elif opcode == 0xe0:    # CPX immediate
            zero = x == fetch()
        elif opcode == 0xd0:    # BNE relative to the next instruction
            offset = fetch()
            if not zero:
                pc += offset if offset < 0x80 else offset - 0x100
        elif opcode == 0xa9:    # LDA immediate
            a = fetch()
        else:
            raise ValueError(f"Unknown opcode 0x{opcode:02X} at 0x{pc - 1:04X}")
    return ram


if __name__ == "__main__":
    flag, program = load_program()
    ram = run(flag, program)
    print("Flag: " + ram[0x40:0x40 + len(flag)].decode("ascii"))
```

#### Step-6

I checked the three rows of memory starting at `0x0040` with `xxd`.

```console
$ python3 -B -c 'import exploit, sys; sys.stdout.buffer.write(exploit.run(*exploit.load_program()))' | xxd -g1 -s 0x40 -l 48
00000040: 43 54 46 6c 65 61 72 6e 7b 68 30 6d 33 5f 63 30  CTFlearn{h0m3_c0
00000050: 6d 70 75 74 33 72 5f 72 33 76 30 6c 75 74 31 30  mput3r_r3v0lut10
00000060: 6e 7d 00 00 00 00 00 00 00 00 00 00 00 00 00 00  n}..............
```

The last two characters, `n}`, are at `0x0060` and `0x0061`. Reading exactly 34 bytes from `0x0040` gives us the flag.

```console
$ python3 exploit.py
Flag: CTFlearn{h0m3_c0mput3r_r3v0lut10n}
```
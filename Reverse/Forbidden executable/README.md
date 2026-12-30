## Forbidden executable

The main idea finding the flag is to read the value of ECX when the program exits in normal (no-debugger) execution, which a straight disassembly cannot give you: the binary is built to desync linear disassemblers and to drop any attached debugger before it finishes. The real control flow has to be reconstructed or emulated, and once you do that you see ECX is computed by a small 16-bit arithmetic chain, not by the block a disassembler shows.

The binary is a tiny 1536-byte 32-bit PE with two sections and two imports, `MessageBoxA` and `NtSetInformationThread`. The entry point is at `0x401000`.

#### Step-1: Defeat the jmp-into-self anti-disassembly

The entry is a run of `eb ff` bytes. `eb ff` is `jmp -1`, which jumps one byte forward, landing on its own `ff` byte, which then decodes as `ff c0` (`inc eax`). Any linear disassembler desyncs at the first `eb ff` and shows nonsense from there. The real flow through this region is just `inc eax` / `dec eax` / `nop` noise that nets to nothing, then `mov eax, 0` and `mov cx, 0xbeef`.

#### Step-2: Recognize the anti-debug call

Execution reaches a call that pushes `0`, `0`, `0x11`, and `0xfffffffe` and invokes `NtSetInformationThread`. The arguments are `NtSetInformationThread(GetCurrentThread() = -2, ThreadInformationClass = 0x11, NULL, 0)`, where `0x11` is `ThreadHideFromDebugger`. After this call a debugger loses the thread, so you cannot single-step to the end, which is the symptom described. It does not change the program's control flow, so it is safe to model as a normal stdcall that returns success.

#### Step-3: Follow the push/ret trampolines and the real ECX chain

After the anti-debug call the code does not use a normal `ret`. It manipulates ECX in 16-bit pieces and routes control with pushed addresses and `ret`:

```
mov cx, 0xbeef
add cx, 0xc0de      -> cx = 0x7fcd
(push/ret trampoline)
xor cx, 0x5362      -> cx = 0x2caf
```

Nothing after this touches ECX, so ECX holds `0x2caf` when the program exits.

#### Step-4: Spot the opaque predicate that hides the decoy

Control returns to `0x401020`, which runs `mov ax, 0x04eb; inc eax; jnz 0x401022`. The result of the `inc` is never zero, so the `jnz` is always taken. It jumps into the middle of a `call` instruction at `0x401028` (the `0xc3` byte, which is a `ret`). That always-taken branch skips a whole block of decoy arithmetic at `0x401032` that a disassembler would show as live. The code then rides two `ret`s back to the kernel and the process exits with ECX = `0x2caf`.

#### Step-5: Convert to decimal

`0x2caf` = 11439.

#### Decoys and dead ends

The block at `0x401032` (`add ecx, 0xc0de; and ecx, 0xff00; xor eax, ecx`) is never executed, but a linear disassembler shows it as the ECX logic. Trusting it gives `(0xbeef + 0xc0de) & 0xff00 = 0x7f00 = 32512`, so `CTFlearn{32512}` is the trap answer the binary is built around. The real answer is `CTFlearn{11439}`.

#### Pitfalls and lessons

- Do not trust the disassembler's view after the first `eb ff`. Linear disassembly is desynced from that point, and the instruction boundaries it prints are wrong.
- The `jnz` at `0x401020` is an opaque predicate, always taken. It is easy to assume the fall-through branch (the decoy arithmetic) runs, which produces the wrong ECX.
- Do not try to debug to the end. The `ThreadHideFromDebugger` call detaches the thread, so single-stepping past it fails and you cannot read ECX dynamically that way.
- The overlapping instructions (a `jmp` into the middle of a `call`, a `ret` taken from the second byte of a 5-byte instruction) are easy to misread by eye. Emulating the real control flow byte by byte removes the guesswork.
- Model the hide-from-debugger call as a register-neutral stdcall that returns success. It is the anti-debug mechanism, not part of the arithmetic.

#### Script

Runs on `python3` alone, no third-party packages. It parses the PE, emulates the real control flow past all three tricks, and prints the result.

```python
#!/usr/bin/env python3
"""
Challenge workflow:

Find the value of ECX when the binary exits in normal (no-debugger) execution,
reported as a decimal in CTFlearn{...} format.

Why linear disassembly fails:
  1. Anti-disassembly: the entry is a run of "eb ff" (jmp -1) instructions. Each one
     jumps one byte forward, into its own "ff" byte, which then decodes as "ff c0"
     (inc eax). A linear disassembler desyncs here and shows nonsense; the real flow
     is just inc eax / dec eax / nop noise, then mov eax, 0.
  2. Opaque predicate: at 0x401020 the code does mov ax,0x04eb; inc eax; jnz 0x401022.
     The result is never zero, so the jnz is always taken and jumps into the middle of
     a call instruction (0x401028, the 0xc3 byte = ret). That skips a block of DECOY
     arithmetic at 0x401032 (add ecx,0xc0de; and ecx,0xff00; xor eax,ecx), which exists
     only to mislead static analysis.
  3. Anti-debug: NtSetInformationThread(-2, 0x11, 0, 0) is ThreadHideFromDebugger, so a
     debugger cannot single-step to the end.

The real ECX value is a 16-bit chain spread across push/ret trampolines:
    mov cx, 0xbeef ; add cx, 0xc0de -> 0x7fcd ; xor cx, 0x5362 -> 0x2caf
Nothing after that touches ECX, so ECX = 0x2caf = 11439 at exit.

Decoy: trusting a linear disassembler gives (0xbeef + 0xc0de) & 0xff00 = 0x7f00 = 32512.
That is wrong; the answer is 11439.

This script parses the PE and emulates the real control flow (modelling the hide-from-
debugger syscall as a register-neutral stdcall that returns STATUS_SUCCESS), then prints
the result. Pure python3, no third-party packages.
"""

import sys
import struct

EXE = sys.argv[1] if len(sys.argv) > 1 else "impossible_disasm.exe"


def load_text(path):
    """Parse the PE and return (image_base, entry_va, {addr: byte} for the code section)."""
    d = open(path, "rb").read()
    e = struct.unpack_from("<I", d, 0x3C)[0]
    coff = e + 4
    nsec, optsz = struct.unpack_from("<H", d, coff + 2)[0], struct.unpack_from("<H", d, coff + 16)[0]
    opt = coff + 20
    entry_rva = struct.unpack_from("<I", d, opt + 16)[0]
    image_base = struct.unpack_from("<I", d, opt + 28)[0]
    sh = opt + optsz
    mem = {}
    entry_va = image_base + entry_rva
    for i in range(nsec):
        off = sh + i * 40
        va, _, rsz, ptr = struct.unpack_from("<I", d, off + 12)[0], 0, struct.unpack_from("<I", d, off + 16)[0], struct.unpack_from("<I", d, off + 20)[0]
        vsz = struct.unpack_from("<I", d, off + 8)[0]
        raw = d[ptr:ptr + rsz]
        for j, b in enumerate(raw):
            mem[image_base + va + j] = b
    return image_base, entry_va, mem


def emulate(image_base, entry_va, mem):
    R = {"eax": 0, "ecx": 0, "edx": 0, "ebx": 0, "esp": 0x300000, "ebp": 0, "esi": 0, "edi": 0}
    ZF = 0
    KRET = 0xDEAD0000
    stack = {}

    def push(v):
        R["esp"] = (R["esp"] - 4) & 0xFFFFFFFF
        stack[R["esp"]] = v & 0xFFFFFFFF

    def pop():
        v = stack.get(R["esp"], 0)
        R["esp"] = (R["esp"] + 4) & 0xFFFFFFFF
        return v

    u32 = lambda v: v & 0xFFFFFFFF
    s8 = lambda b: b - 256 if b >= 128 else b
    rd = lambda a: mem.get(a, 0)
    i32 = lambda a: struct.unpack("<i", bytes(rd(a + k) for k in range(4)))[0]
    u16 = lambda a: rd(a) | (rd(a + 1) << 8)

    push(KRET)                      # the thread's return-to-kernel address
    eip, steps = entry_va, 0
    while True:
        steps += 1
        if steps > 100000:
            raise RuntimeError("runaway emulation")
        if eip == KRET:
            return R, steps         # program exited
        if eip >= image_base + 0x2000:
            # import thunk -> NtSetInformationThread: stdcall(4 args), ret 0x10, eax=0
            ret = pop(); R["esp"] = u32(R["esp"] + 16); R["eax"] = 0; eip = ret; continue
        b0, b1 = rd(eip), rd(eip + 1)
        if b0 == 0xEB:                                   # jmp rel8
            eip = u32(eip + 2 + s8(b1)); continue
        if b0 == 0x90:                                   # nop
            eip += 1; continue
        if b0 == 0x48:                                   # dec eax
            R["eax"] = u32(R["eax"] - 1); ZF = int(R["eax"] == 0); eip += 1; continue
        if b0 == 0x40:                                   # inc eax
            R["eax"] = u32(R["eax"] + 1); ZF = int(R["eax"] == 0); eip += 1; continue
        if b0 == 0xFF and b1 == 0xC0:                    # inc eax
            R["eax"] = u32(R["eax"] + 1); ZF = int(R["eax"] == 0); eip += 2; continue
        if b0 == 0xB8:                                   # mov eax, imm32
            R["eax"] = struct.unpack("<I", bytes(rd(eip + 1 + k) for k in range(4)))[0]; eip += 5; continue
        if b0 == 0x66 and b1 == 0xB9:                    # mov cx, imm16
            R["ecx"] = (R["ecx"] & 0xFFFF0000) | u16(eip + 2); eip += 4; continue
        if b0 == 0x66 and b1 == 0xB8:                    # mov ax, imm16
            R["eax"] = (R["eax"] & 0xFFFF0000) | u16(eip + 2); eip += 4; continue
        if b0 == 0x75:                                   # jnz rel8
            nx = eip + 2; eip = u32(nx + s8(b1)) if ZF == 0 else nx; continue
        if b0 == 0x0F and b1 == 0x85:                    # jnz rel32
            nx = eip + 6; eip = u32(nx + i32(eip + 2)) if ZF == 0 else nx; continue
        if b0 == 0xE8:                                   # call rel32
            nx = eip + 5; push(nx); eip = u32(nx + i32(eip + 1)); continue
        if b0 == 0xC3:                                   # ret
            eip = pop(); continue
        if b0 == 0x5D:                                   # pop ebp
            R["ebp"] = pop(); eip += 1; continue
        if b0 == 0x6A:                                   # push imm8 (sign-extended)
            push(u32(s8(b1))); eip += 2; continue
        if b0 == 0x68:                                   # push imm32
            push(struct.unpack("<I", bytes(rd(eip + 1 + k) for k in range(4)))[0]); eip += 5; continue
        if b0 == 0x31 and b1 == 0xC8:                    # xor eax, ecx
            R["eax"] = u32(R["eax"] ^ R["ecx"]); ZF = int(R["eax"] == 0); eip += 2; continue
        if b0 == 0x81 and b1 == 0xC1:                    # add ecx, imm32   (decoy, bypassed)
            R["ecx"] = u32(R["ecx"] + struct.unpack("<I", bytes(rd(eip + 2 + k) for k in range(4)))[0]); eip += 6; continue
        if b0 == 0x81 and b1 == 0xE1:                    # and ecx, imm32   (decoy, bypassed)
            R["ecx"] = u32(R["ecx"] & struct.unpack("<I", bytes(rd(eip + 2 + k) for k in range(4)))[0]); eip += 6; continue
        if b0 == 0x66 and b1 == 0x81 and rd(eip + 2) == 0xC1:   # add cx, imm16
            R["ecx"] = (R["ecx"] & 0xFFFF0000) | ((R["ecx"] + u16(eip + 3)) & 0xFFFF); eip += 5; continue
        if b0 == 0x66 and b1 == 0x81 and rd(eip + 2) == 0xF1:   # xor cx, imm16
            R["ecx"] = (R["ecx"] & 0xFFFF0000) | (((R["ecx"] & 0xFFFF) ^ u16(eip + 3)) & 0xFFFF); eip += 5; continue
        raise RuntimeError("unhandled opcode at 0x%x: %02x %02x %02x" % (eip, b0, b1, rd(eip + 2)))


def main():
    image_base, entry_va, mem = load_text(EXE)
    print("[*] %s  image base 0x%x  entry 0x%x" % (EXE, image_base, entry_va))
    R, steps = emulate(image_base, entry_va, mem)
    ecx = R["ecx"]
    print("[*] emulated to exit in %d steps" % steps)
    print("[*] ECX at exit = 0x%08x (low word 0x%04x) = %d" % (ecx, ecx & 0xFFFF, ecx))
    print()
    print("FLAG: CTFlearn{%d}" % (ecx & 0xFFFFFFFF))


if __name__ == "__main__":
    main()
```

Finally the flag becomes: `CTFlearn{11439}`
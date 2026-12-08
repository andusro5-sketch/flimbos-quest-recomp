#!/usr/bin/env python3
"""recomp.py - static recompiler: 6502 machine code of the game -> C (src/game/recomp_gen.c).

Input:  a RAM image of the running game (tape build) and a coverage map (executed opcode addresses).
Output: one C function  void recomp_run(u16 entry)  containing every known instruction as a labelled block,
        plus the list of entry points (hook addresses) and per-entry metadata.

Exactness rules (see docs/ARCHITECTURE.md "Recompiled code"):
  * every instruction first checks its opcode byte in RAM; if it differs, control returns to the emulator at that pc
  * operands are read from RAM when executed (self-modified operands work); branch offsets and JSR/JMP targets must
    equal the statically known value, otherwise control returns to the emulator before the instruction
  * memory accesses go through the bus (I/O, banking, CPU port); read-modify-write does the 6502 double write
  * cycles are counted per instruction (base + page cross + taken branch)
  * JSR pushes the real return address; after the callee returns, M.pc must equal the return point, otherwise
    (stack tricks) control returns to the emulator, which continues exactly where the 6502 would
  * backward branches yield to the emulator once >= YIELD cycles have run, so interrupts happen on time
Usage: recomp.py out.c ram1.bin cov1.bin [ram2.bin cov2.bin ...]   (one RAM image + coverage per level)
"""
import sys

# ---- opcode table: name, mode, base cycles ----
OPS = {}
def op(code, name, mode, cyc): OPS[code] = (name, mode, cyc)
for n, b in [('ORA', 0x00), ('AND', 0x20), ('EOR', 0x40), ('ADC', 0x60), ('STA', 0x80), ('LDA', 0xA0), ('CMP', 0xC0), ('SBC', 0xE0)]:
    for o, md, c in [(0x09, 'imm', 2), (0x05, 'zp', 3), (0x15, 'zpx', 4), (0x0D, 'abs', 4), (0x1D, 'abx', 4), (0x19, 'aby', 4), (0x01, 'izx', 6), (0x11, 'izy', 5)]:
        if n == 'STA' and md == 'imm': continue
        cc = c
        if n == 'STA' and md in ('abx', 'aby'): cc = 5
        if n == 'STA' and md == 'izy': cc = 6
        op(b | o, n, md, cc)
for n, b in [('ASL', 0x00), ('ROL', 0x20), ('LSR', 0x40), ('ROR', 0x60)]:
    op(b | 0x0A, n, 'acc', 2)
    for o, md, c in [(0x06, 'zp', 5), (0x16, 'zpx', 6), (0x0E, 'abs', 6), (0x1E, 'abx', 7)]: op(b | o, n, md, c)
for n, b in [('DEC', 0xC0), ('INC', 0xE0)]:
    for o, md, c in [(0x06, 'zp', 5), (0x16, 'zpx', 6), (0x0E, 'abs', 6), (0x1E, 'abx', 7)]: op(b | o, n, md, c)
for code, n, md, c in [
    (0xA2, 'LDX', 'imm', 2), (0xA6, 'LDX', 'zp', 3), (0xB6, 'LDX', 'zpy', 4), (0xAE, 'LDX', 'abs', 4), (0xBE, 'LDX', 'aby', 4),
    (0xA0, 'LDY', 'imm', 2), (0xA4, 'LDY', 'zp', 3), (0xB4, 'LDY', 'zpx', 4), (0xAC, 'LDY', 'abs', 4), (0xBC, 'LDY', 'abx', 4),
    (0x86, 'STX', 'zp', 3), (0x96, 'STX', 'zpy', 4), (0x8E, 'STX', 'abs', 4),
    (0x84, 'STY', 'zp', 3), (0x94, 'STY', 'zpx', 4), (0x8C, 'STY', 'abs', 4),
    (0xE0, 'CPX', 'imm', 2), (0xE4, 'CPX', 'zp', 3), (0xEC, 'CPX', 'abs', 4),
    (0xC0, 'CPY', 'imm', 2), (0xC4, 'CPY', 'zp', 3), (0xCC, 'CPY', 'abs', 4),
    (0x24, 'BIT', 'zp', 3), (0x2C, 'BIT', 'abs', 4),
    (0x4C, 'JMP', 'abs', 3), (0x6C, 'JMP', 'ind', 5), (0x20, 'JSR', 'abs', 6), (0x60, 'RTS', 'imp', 6), (0x40, 'RTI', 'imp', 6),
    (0x48, 'PHA', 'imp', 3), (0x08, 'PHP', 'imp', 3), (0x68, 'PLA', 'imp', 4), (0x28, 'PLP', 'imp', 4),
    (0xAA, 'TAX', 'imp', 2), (0x8A, 'TXA', 'imp', 2), (0xA8, 'TAY', 'imp', 2), (0x98, 'TYA', 'imp', 2), (0xBA, 'TSX', 'imp', 2), (0x9A, 'TXS', 'imp', 2),
    (0xE8, 'INX', 'imp', 2), (0xCA, 'DEX', 'imp', 2), (0xC8, 'INY', 'imp', 2), (0x88, 'DEY', 'imp', 2),
    (0x18, 'CLC', 'imp', 2), (0x38, 'SEC', 'imp', 2), (0x58, 'CLI', 'imp', 2), (0x78, 'SEI', 'imp', 2),
    (0xD8, 'CLD', 'imp', 2), (0xF8, 'SED', 'imp', 2), (0xB8, 'CLV', 'imp', 2), (0xEA, 'NOP', 'imp', 2),
    (0xA7, 'LAX', 'zp', 3), (0xB7, 'LAX', 'zpy', 4), (0xAF, 'LAX', 'abs', 4), (0xBF, 'LAX', 'aby', 4), (0xA3, 'LAX', 'izx', 6), (0xB3, 'LAX', 'izy', 5),
    (0x87, 'SAX', 'zp', 3), (0x97, 'SAX', 'zpy', 4), (0x8F, 'SAX', 'abs', 4), (0x83, 'SAX', 'izx', 6),
]:
    op(code, n, md, c)
for n, c in [('BPL', 0x10), ('BMI', 0x30), ('BVC', 0x50), ('BVS', 0x70), ('BCC', 0x90), ('BCS', 0xB0), ('BNE', 0xD0), ('BEQ', 0xF0)]:
    op(c, n, 'rel', 2)
LEN = {'imp': 1, 'acc': 1, 'imm': 2, 'zp': 2, 'zpx': 2, 'zpy': 2, 'izx': 2, 'izy': 2, 'rel': 2, 'abs': 3, 'abx': 3, 'aby': 3, 'ind': 3}
COND = {'BPL': '!M.fn', 'BMI': 'M.fn', 'BVC': '!M.fv', 'BVS': 'M.fv', 'BCC': '!M.fc', 'BCS': 'M.fc', 'BNE': '!M.fz', 'BEQ': 'M.fz'}
YIELD = 63

def main():
    # usage: recomp.py out.c ram1.bin cov1.bin [ram2.bin cov2.bin ...]  (one pair per level; earlier pairs win)
    out = sys.argv[1]
    pairs = [(bytearray(open(sys.argv[i], 'rb').read()), open(sys.argv[i + 1], 'rb').read()) for i in range(2, len(sys.argv), 2)]
    code = {}
    for ram, cov in pairs:
        work = [x for x in range(65536) if cov[x] and ram[x] in OPS and x not in code]
        seen = set(code)
        while work:
            a = work.pop()
            while a not in seen and ram[a] in OPS:
                seen.add(a)
                n, md, c = OPS[ram[a]]
                l = LEN[md]
                code[a] = (ram[a], [ram[(a + k) & 0xFFFF] for k in range(1, l)])
                if md == 'rel':
                    o = ram[(a + 1) & 0xFFFF]; work.append((a + 2 + (o - 256 if o & 0x80 else o)) & 0xFFFF)
                if n == 'JSR' or (n == 'JMP' and md == 'abs'):
                    work.append(ram[(a + 1) & 0xFFFF] | ram[(a + 2) & 0xFFFF] << 8)
                if n in ('RTS', 'RTI', 'JMP'):
                    break
                a = (a + l) & 0xFFFF
    # skip the cassette loader area (native hooks own it) and the stack page
    # the stack page is data; the cassette loader ($7660) and button wait ($5077) keep their native hooks (recomp_install)
    code = {a: v for a, v in code.items() if not (0x100 <= a < 0x200)}
    # entry points replaced by hand-written native routines (boot_tape.c) are never translated,
    # so a translated JSR to them bails to the dispatcher and the native hook runs
    for a in (0x7660, 0x5077):
        code.pop(a, None)
    # entry points: JSR targets, executed indirect targets we cannot know -> hooks at every post-JSR label,
    # backward-branch targets and every label reachable only dynamically (interrupt handlers: from coverage)
    entries = set()
    for a, (opc, ops) in code.items():
        n, md, c = OPS[opc]
        if n == 'JSR': entries.add(ops[0] | ops[1] << 8); entries.add((a + 3) & 0xFFFF)
        if n == 'JMP' and md == 'abs' and (ops[0] | ops[1] << 8) <= a: entries.add(ops[0] | ops[1] << 8)
        if md == 'rel':
            t = (a + 2 + (ops[0] - 256 if ops[0] & 0x80 else ops[0])) & 0xFFFF
            if t <= a: entries.add(t)
    # code that starts a block nobody falls/branches into is an entry too (vector / RTS-dispatch / JMP() targets)
    reached = set()
    for a, (opc, ops) in code.items():
        n, md, c = OPS[opc]
        if n not in ('RTS', 'RTI', 'JMP'): reached.add((a + LEN[md]) & 0xFFFF)
        if md == 'rel': reached.add((a + 2 + (ops[0] - 256 if ops[0] & 0x80 else ops[0])) & 0xFFFF)
        if n == 'JMP' and md == 'abs': reached.add(ops[0] | ops[1] << 8)
    for a in code:
        if a not in reached: entries.add(a)
    # every instruction is an entry: after an interrupt returns (or any emulated step) native code resumes at once
    entries = sorted(code)

    L = []
    w = L.append
    w('/* GENERATED by tools/recomp.py from the original tape build - do not edit by hand. */')
    w('#include "recomp.h"')
    w('#define RAM(a) M.ram[(u16)(a)]')
    w('#define BAIL(addr_) do { M.pc = (u16)(addr_); rc_bailed = 1; return; } while (0)')
    w('#define CHK(addr_, opc_) if (RAM(addr_) != (opc_)) BAIL(addr_)')
    w('void recomp_run(u16 entry) {')
    w('    switch (entry) {')
    for e in entries: w(f'    case 0x{e:04X}: goto L{e:04X};')
    w('    default: M.pc = entry; return;')
    w('    }')
    addrs = sorted(code)
    nexttext = {addrs[i]: (addrs[i + 1] if i + 1 < len(addrs) else None) for i in range(len(addrs))}
    RMWF = {'ASL': 'rc_asl', 'ROL': 'rc_rol', 'LSR': 'rc_lsr', 'ROR': 'rc_ror', 'INC': 'rc_inc', 'DEC': 'rc_dec'}
    def go(a, tgt):
        """continue at tgt (native if known; yield to the emulator at frame boundaries on backward jumps)"""
        if tgt in code:
            y = 'if (M.frame != rc_frame0) BAIL(0x%04X); ' % tgt if tgt <= a else ''
            return f'{y}goto L{tgt:04X};'
        return f'BAIL(0x{tgt:04X});'
    for a in addrs:
        opc, ops = code[a]
        n, md, c = OPS[opc]
        l = LEN[md]
        nxt = (a + l) & 0xFFFF
        o1 = f'RAM(0x{(a + 1) & 0xFFFF:04X})'
        o16 = f'(u16)(RAM(0x{(a + 1) & 0xFFFF:04X}) | (RAM(0x{(a + 2) & 0xFFFF:04X}) << 8))'
        E = []                                   # body lines
        def e(x): E.append('    ' + x)
        end = f'if (RC_END(0)) BAIL(0x{nxt:04X});'
        checks = ''
        # ---- control flow ----
        if md == 'rel':
            off = ops[0]; tgt = (a + 2 + (off - 256 if off & 0x80 else off)) & 0xFFFF
            pcross = (tgt & 0xFF00) != (nxt & 0xFF00)
            checks = f' if ({o1} != 0x{off:02X}) {{ rc_branch_dyn(0x{a:04X}, {COND[n]}); return; }}'
            e('RC_INS(); RC_F(); RC_F();')
            if pcross:
                e(f'if ({COND[n]}) {{ RC_F(); RC_F(); if (RC_END(0)) BAIL(0x{tgt:04X}); {go(a, tgt)} }}')
            else:
                e(f'if ({COND[n]}) {{ RC_F(); if (RC_END(1)) BAIL(0x{tgt:04X}); {go(a, tgt)} }}')
            e(end)
            # not taken: continue at the next instruction, which is not always the next label in the text (code
            # loaded at the same address by different levels is translated side by side)
            if nxt not in code: e(f'BAIL(0x{nxt:04X});')
            elif nexttext[a] != nxt: e(f'goto L{nxt:04X};')
        elif n == 'JMP' and md == 'abs':
            tgt = ops[0] | ops[1] << 8
            checks = f' if ({o16} != 0x{tgt:04X}) {{ rc_jmp_dyn(0x{a:04X}); return; }}'
            e(f'RC_INS(); RC_F(); RC_F(); RC_F(); if (RC_END(0)) BAIL(0x{tgt:04X}); {go(a, tgt)}')
        elif n == 'JMP' and md == 'ind':
            e(f'RC_INS(); RC_F(); RC_F(); RC_F();')
            e(f'{{ u16 p = {o16}; u16 h = (u16)((p & 0xFF00) | ((p + 1) & 0xFF)); u8 lo = rc_rd(p); u8 hi = rc_rd(h);')
            e(f'  u16 t2 = (u16)(lo | (hi << 8)); machine_end_instruction(0); BAIL(t2); }}')
        elif n == 'JSR':
            tgt = ops[0] | ops[1] << 8; ret = (a + 2) & 0xFFFF
            checks = f' if ({o16} != 0x{tgt:04X}) {{ rc_jsr_dyn(0x{a:04X}); return; }}'
            e(f'RC_INS(); RC_F(); RC_F(); RC_F(); rc_push(0x{ret >> 8:02X}); rc_push(0x{ret & 0xFF:02X}); RC_F();')
            e(f'if (RC_END(0)) BAIL(0x{tgt:04X});')
            if tgt in code:
                e(f'recomp_run(0x{tgt:04X}); if (M.pc != 0x{nxt:04X} || rc_bailed || M.take_irq || M.take_nmi || M.frame != rc_frame0) return;')
                if nxt not in code: e(f'BAIL(0x{nxt:04X});')
                elif nexttext[a] != nxt: e(f'goto L{nxt:04X};')
            else:
                e(f'BAIL(0x{tgt:04X});')
        elif n == 'RTS':
            e('RC_INS(); RC_F(); RC_F(); RC_F(); { u8 lo = rc_pop(), hi = rc_pop(); M.pc = (u16)((hi << 8) | lo); RC_F(); M.pc++; }')
            e('machine_end_instruction(0); return;')
        elif n == 'RTI':
            e('RC_INS(); RC_F(); RC_F(); RC_F(); rc_setp(rc_pop()); { u8 lo = rc_pop(), hi = rc_pop(); M.pc = (u16)((hi << 8) | lo); }')
            e('machine_end_instruction(0); return;')
        else:
            # ---- addressing (cycles exactly as in machine.c) ----
            e('RC_INS(); RC_F();')                                   # opcode
            rmw = n in RMWF and md != 'acc'
            write = n in ('STA', 'STX', 'STY', 'SAX')
            if md == 'imm': e('RC_F();'); val = o1
            elif md in ('imp', 'acc'): e('RC_F();'); val = None
            else:
                if md == 'zp': e(f'RC_F(); u16 ea = {o1};')
                elif md in ('zpx', 'zpy'):
                    r = 'M.x' if md == 'zpx' else 'M.y'; e(f'RC_F(); RC_F(); u16 ea = (u8)({o1} + {r});')
                elif md == 'abs': e(f'RC_F(); RC_F(); u16 ea = {o16};')
                elif md in ('abx', 'aby'):
                    r = 'M.x' if md == 'abx' else 'M.y'
                    e(f'RC_F(); RC_F(); u16 base = {o16}; u16 ea = (u16)(base + {r}); u16 un = (u16)((base & 0xFF00) | (ea & 0xFF));')
                    if write or rmw: e('rc_rd(un);')
                    else: e('if (un != ea) rc_rd(un);')
                elif md == 'izx':
                    e(f'RC_F(); RC_F(); u8 z = (u8)({o1} + M.x); u8 lo = rc_rd(z); u8 hi = rc_rd((u8)(z + 1)); u16 ea = (u16)(lo | (hi << 8));')
                elif md == 'izy':
                    e(f'RC_F(); u8 z = {o1}; u8 lo = rc_rd(z); u8 hi = rc_rd((u8)(z + 1)); u16 base = (u16)(lo | (hi << 8)); u16 ea = (u16)(base + M.y); u16 un = (u16)((base & 0xFF00) | (ea & 0xFF));')
                    if write: e('rc_rd(un);')
                    else: e('if (un != ea) rc_rd(un);')
                val = 'rc_rd(ea)'
            # ---- operation ----
            if n in ('LDA', 'LDX', 'LDY'): e(f'M.{n[2].lower()} = cpu_nz({val});')
            elif n == 'LAX': e(f'M.a = M.x = cpu_nz({val});')
            elif n == 'STA': e('rc_wr(ea, M.a);')
            elif n == 'STX': e('rc_wr(ea, M.x);')
            elif n == 'STY': e('rc_wr(ea, M.y);')
            elif n == 'SAX': e('rc_wr(ea, (u8)(M.a & M.x));')
            elif n == 'ORA': e(f'M.a = cpu_nz(M.a | {val});')
            elif n == 'AND': e(f'M.a = cpu_nz(M.a & {val});')
            elif n == 'EOR': e(f'M.a = cpu_nz(M.a ^ {val});')
            elif n == 'ADC': e(f'cpu_adc({val});')
            elif n == 'SBC': e(f'cpu_sbc({val});')
            elif n in ('CMP', 'CPX', 'CPY'): e(f'cpu_cmp(M.{ {"CMP": "a", "CPX": "x", "CPY": "y"}[n] }, {val});')
            elif n == 'BIT': e(f'{{ u8 t = {val}; M.fz = !(M.a & t); M.fn = t >> 7; M.fv = (t >> 6) & 1; }}')
            elif n in RMWF:
                if md == 'acc': e(f'M.a = {RMWF[n]}(M.a);')
                else: e(f'{{ u8 t = rc_rd(ea); rc_wr(ea, t); t = {RMWF[n]}(t); rc_wr(ea, t); }}')
            elif n == 'PHA': e('rc_push(M.a);')
            elif n == 'PHP': e('rc_push(rc_getp());')
            elif n == 'PLA': e('RC_F(); M.a = cpu_nz(rc_pop());')
            elif n == 'PLP': e('RC_F(); rc_setp(rc_pop());')
            elif n in ('TAX', 'TXA', 'TAY', 'TYA', 'TSX'):
                d, s_ = {'TAX': ('x', 'a'), 'TXA': ('a', 'x'), 'TAY': ('y', 'a'), 'TYA': ('a', 'y'), 'TSX': ('x', 'sp')}[n]
                e(f'M.{d} = cpu_nz(M.{s_});')
            elif n == 'TXS': e('M.sp = M.x;')
            elif n in ('INX', 'DEX', 'INY', 'DEY'):
                r = 'x' if 'X' in n else 'y'; dl = '+ 1' if n.startswith('IN') else '- 1'
                e(f'M.{r} = cpu_nz((u8)(M.{r} {dl}));')
            elif n in ('CLC', 'SEC', 'CLI', 'SEI', 'CLD', 'SED', 'CLV'):
                e({'CLC': 'M.fc = 0;', 'SEC': 'M.fc = 1;', 'CLI': 'M.fi = 0;', 'SEI': 'M.fi = 1;', 'CLD': 'M.fd = 0;', 'SED': 'M.fd = 1;', 'CLV': 'M.fv = 0;'}[n])
            elif n == 'NOP': pass
            else:
                E = ['    BAIL(0x%04X);' % a]
            if not E[0].strip().startswith('BAIL'):
                e(end)
                if nxt not in code: e(f'BAIL(0x{nxt:04X});')
                elif nexttext[a] != nxt: e(f'goto L{nxt:04X};')
        w(f'L{a:04X}: CHK(0x{a:04X}, 0x{opc:02X});{checks} M.opc = 0x{a:04X}; {{')
        for x in E: w(x)
        w('    }')
    w('}')
    w('const u16 recomp_entries[] = {' + ', '.join(f'0x{e:04X}' for e in entries) + ', 0};')
    w(f'const int recomp_instruction_count = {len(code)};')
    open(out, 'w').write('\n'.join(L) + '\n')
    print(f'recomp: {len(code)} instructions, {len(entries)} entry points -> {out}')

if __name__ == '__main__':
    main()

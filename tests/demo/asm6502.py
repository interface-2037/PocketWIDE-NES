#!/usr/bin/env python3
"""A small two-pass 6502 assembler for the PocketWIDE demo (no external tools). Syntax:
  label:            ; comment          .org $8000   .byte 1,$02,<label,>label   .word label   NAME = expr
  lda #$10 / lda $10 / lda $1234 / lda $10,x / lda $1234,y / lda ($10),y / lda ($10,x) / jmp (label) / asl a
Expressions: numbers ($hex, %bin, dec), labels, + - * and < > (low/high byte). Zero page is chosen when the value
is known in pass 1 and fits, unless the operand starts with '!' (force absolute)."""
import re, sys

OPS = {  # mnemonic: {mode: opcode}
 'adc': dict(imm=0x69, zp=0x65, zpx=0x75, abs=0x6D, absx=0x7D, absy=0x79, indx=0x61, indy=0x71),
 'and': dict(imm=0x29, zp=0x25, zpx=0x35, abs=0x2D, absx=0x3D, absy=0x39, indx=0x21, indy=0x31),
 'asl': dict(acc=0x0A, zp=0x06, zpx=0x16, abs=0x0E, absx=0x1E),
 'bit': dict(zp=0x24, abs=0x2C),
 'cmp': dict(imm=0xC9, zp=0xC5, zpx=0xD5, abs=0xCD, absx=0xDD, absy=0xD9, indx=0xC1, indy=0xD1),
 'cpx': dict(imm=0xE0, zp=0xE4, abs=0xEC), 'cpy': dict(imm=0xC0, zp=0xC4, abs=0xCC),
 'dec': dict(zp=0xC6, zpx=0xD6, abs=0xCE, absx=0xDE),
 'eor': dict(imm=0x49, zp=0x45, zpx=0x55, abs=0x4D, absx=0x5D, absy=0x59, indx=0x41, indy=0x51),
 'inc': dict(zp=0xE6, zpx=0xF6, abs=0xEE, absx=0xFE),
 'jmp': dict(abs=0x4C, ind=0x6C), 'jsr': dict(abs=0x20),
 'lda': dict(imm=0xA9, zp=0xA5, zpx=0xB5, abs=0xAD, absx=0xBD, absy=0xB9, indx=0xA1, indy=0xB1),
 'ldx': dict(imm=0xA2, zp=0xA6, zpy=0xB6, abs=0xAE, absy=0xBE),
 'ldy': dict(imm=0xA0, zp=0xA4, zpx=0xB4, abs=0xAC, absx=0xBC),
 'lsr': dict(acc=0x4A, zp=0x46, zpx=0x56, abs=0x4E, absx=0x5E),
 'ora': dict(imm=0x09, zp=0x05, zpx=0x15, abs=0x0D, absx=0x1D, absy=0x19, indx=0x01, indy=0x11),
 'rol': dict(acc=0x2A, zp=0x26, zpx=0x36, abs=0x2E, absx=0x3E),
 'ror': dict(acc=0x6A, zp=0x66, zpx=0x76, abs=0x6E, absx=0x7E),
 'sbc': dict(imm=0xE9, zp=0xE5, zpx=0xF5, abs=0xED, absx=0xFD, absy=0xF9, indx=0xE1, indy=0xF1),
 'sta': dict(zp=0x85, zpx=0x95, abs=0x8D, absx=0x9D, absy=0x99, indx=0x81, indy=0x91),
 'stx': dict(zp=0x86, zpy=0x96, abs=0x8E), 'sty': dict(zp=0x84, zpx=0x94, abs=0x8C),
}
IMPL = dict(brk=0x00, clc=0x18, cld=0xD8, cli=0x58, clv=0xB8, dex=0xCA, dey=0x88, inx=0xE8, iny=0xC8, nop=0xEA,
            pha=0x48, php=0x08, pla=0x68, plp=0x28, rti=0x40, rts=0x60, sec=0x38, sed=0xF8, sei=0x78, tax=0xAA,
            tay=0xA8, tsx=0xBA, txa=0x8A, txs=0x9A, tya=0x98)
BR = dict(bcc=0x90, bcs=0xB0, beq=0xF0, bmi=0x30, bne=0xD0, bpl=0x10, bvc=0x50, bvs=0x70)
SIZE = dict(imm=2, zp=2, zpx=2, zpy=2, indx=2, indy=2, abs=3, absx=3, absy=3, ind=3, acc=1)


class AsmError(Exception):
    pass


def assemble(src):
    syms = {}
    def ev(e, final):
        e = e.strip()
        if e.startswith('<'): return ev(e[1:], final) & 0xFF
        if e.startswith('>'): return (ev(e[1:], final) >> 8) & 0xFF
        def num(m):
            t = m.group(0)
            if t.startswith('$'): return str(int(t[1:], 16))
            if t.startswith('%'): return str(int(t[1:], 2))
            if t[0].isdigit(): return t
            if t in syms: return str(syms[t])
            if final: raise AsmError('unknown symbol ' + t)
            return '0'
        x = re.sub(r'\$[0-9A-Fa-f]+|%[01]+|[A-Za-z_][A-Za-z0-9_]*|\d+', num, e)
        if not re.fullmatch(r'[0-9+\-*/() ]+', x): raise AsmError('bad expression ' + e)
        return int(eval(x, {}, {}))
    def known(e):
        try: ev(e.lstrip('<>'), True); return True
        except AsmError: return False
    out = None
    for final in (False, True):
        pc, mem, sizes = 0, {}, {}
        for ln, raw in enumerate(src.splitlines(), 1):
            line = raw.split(';')[0].strip()
            try:
                while True:
                    m = re.match(r'([A-Za-z_][A-Za-z0-9_]*):\s*(.*)', line)
                    if not m: break
                    if not final: syms[m.group(1)] = pc
                    elif syms[m.group(1)] != pc: raise AsmError('label moved ' + m.group(1))
                    line = m.group(2)
                if not line: continue
                m = re.match(r'([A-Za-z_][A-Za-z0-9_]*)\s*=\s*(.+)', line)
                if m: syms[m.group(1)] = ev(m.group(2), final); continue
                op, _, arg = line.partition(' ')
                op = op.lower(); arg = arg.strip()
                if op == '.org': pc = ev(arg, True); continue
                if op == '.byte':
                    for a in arg.split(','):
                        a = a.strip()
                        if a.startswith('"'):
                            for ch in a.strip('"'): mem[pc] = ord(ch); pc += 1
                        else: mem[pc] = ev(a, final) & 0xFF; pc += 1
                    continue
                if op == '.word':
                    for a in arg.split(','):
                        v = ev(a, final); mem[pc] = v & 0xFF; mem[pc + 1] = (v >> 8) & 0xFF; pc += 2
                    continue
                if op in IMPL and not arg: mem[pc] = IMPL[op]; pc += 1; continue
                if op in BR:
                    t = ev(arg, final); d = t - (pc + 2)
                    if final and not -128 <= d <= 127: raise AsmError('branch too far')
                    mem[pc] = BR[op]; mem[pc + 1] = d & 0xFF; pc += 2; continue
                if op not in OPS: raise AsmError('unknown op ' + op)
                modes = OPS[op]; force = False
                if arg.startswith('!'): force = True; arg = arg[1:]
                if arg.lower() in ('a', ''): mode, v = 'acc', 0
                elif arg.startswith('#'): mode, v = 'imm', ev(arg[1:], final) & 0xFF
                elif re.fullmatch(r'\(.*,\s*[xX]\)', arg): mode, v = 'indx', ev(arg[1:-1].rsplit(',', 1)[0], final)
                elif re.fullmatch(r'\(.*\)\s*,\s*[yY]', arg): mode, v = 'indy', ev(arg[1:arg.rindex(')')], final)
                elif re.fullmatch(r'\(.*\)', arg): mode, v = 'ind', ev(arg[1:-1], final)
                else:
                    idx = ''
                    m = re.fullmatch(r'(.*),\s*([xXyY])', arg)
                    if m: arg, idx = m.group(1), m.group(2).lower()
                    v = ev(arg, final)
                    key = (raw, pc)
                    if not final: zp = (not force) and known(arg) and v < 256
                    else: zp = sizes_prev.get(ln, 3) == 2
                    mode = ('zp' if zp else 'abs') + idx
                    if mode not in modes and zp: mode = 'abs' + idx
                    sizes[ln] = SIZE[mode]
                if mode not in modes: raise AsmError('%s has no %s mode' % (op, mode))
                mem[pc] = modes[mode]
                if SIZE[mode] >= 2: mem[pc + 1] = v & 0xFF
                if SIZE[mode] == 3: mem[pc + 2] = (v >> 8) & 0xFF
                pc += SIZE[mode]
            except AsmError as e:
                raise AsmError('line %d: %s: %s' % (ln, e, raw.strip()))
        sizes_prev = sizes
        out = mem
    return out, syms


if __name__ == '__main__':
    mem, syms = assemble(open(sys.argv[1]).read())
    print(len(mem), 'bytes;', ' '.join('%s=%04X' % kv for kv in sorted(syms.items())[:20]))

/* A small 6502 for map programs: runs one of the game's own subroutines out of the loaded ROM (the PRG copy) on a
 * private 2 KB of RAM, so the package can decode a level exactly as the game does without holding any of its code
 * or data. No PPU, no mapper: writes outside the private RAM go nowhere. Official opcodes; decimal mode ignored.
 * VM_ROM(a) must give the ROM byte at CPU address a (>= $8000). */
#ifndef VM6502_H
#define VM6502_H
struct vm { u8 a, x, y, sp, sp0; u32 pc, nz, c, v; };      /* nz: last result (N = bit 7 or bit 8+, Z = low 8 bits zero) */
static u8 vram[2048] __attribute__((aligned(4)));
static struct vm vm;

static u32 vm_rd(u32 a) { return a & 0x8000 ? VM_ROM(a) : a < 0x2000 ? vram[a & 0x7FF] : 0; }
static void vm_wr(u32 a, u32 d) { if (a < 0x2000) vram[a & 0x7FF] = (u8)d; }

/* sets up a call of the subroutine at pc; vm_run then runs up to `limit` instructions of it.
 * Returns 0 when the subroutine has returned, 1 when there is more to run (call again), -1 on an unknown opcode. */
static void vm_start(u32 pc) { vm.pc = pc; vm.sp = 0xFF; vm.sp0 = 0xFF; }
static __attribute__((noinline)) int vm_run(u32 limit)
{
    u32 pc = vm.pc, a = vm.a, x = vm.x, y = vm.y, sp = vm.sp, nz = vm.nz, c = vm.c, v = vm.v;
    const u32 sp0 = vm.sp0;
    int ret = 1;
    while (limit--) {
        u32 op = VM_ROM(pc), b1, ea, t;
        pc++;
        #define IMM()  (b1 = VM_PC(pc), pc++, b1)
        #define VM_PC(p) VM_ROM(p)
        #define ABS()  (t = VM_PC(pc) | VM_PC(pc + 1) << 8, pc += 2, t)
        #define ZP16(z) (vram[(z) & 0xFF] | (u32)vram[((z) + 1) & 0xFF] << 8)
        /* the operand address (or, for immediates, the value) by addressing mode */
        switch (op) {
        /* loads, by far the most used */
        case 0xA9: a = nz = IMM(); continue;
        case 0xA5: a = nz = vram[IMM()]; continue;
        case 0xB5: a = nz = vram[(IMM() + x) & 0xFF]; continue;
        case 0xAD: ea = ABS(); a = nz = vm_rd(ea); continue;
        case 0xBD: ea = ABS() + x; a = nz = vm_rd(ea & 0xFFFF); continue;
        case 0xB9: ea = ABS() + y; a = nz = vm_rd(ea & 0xFFFF); continue;
        case 0xB1: b1 = IMM(); a = nz = vm_rd((ZP16(b1) + y) & 0xFFFF); continue;
        case 0xA1: b1 = IMM() + x; a = nz = vm_rd(ZP16(b1)); continue;
        case 0xA2: x = nz = IMM(); continue;
        case 0xA6: x = nz = vram[IMM()]; continue;
        case 0xB6: x = nz = vram[(IMM() + y) & 0xFF]; continue;
        case 0xAE: ea = ABS(); x = nz = vm_rd(ea); continue;
        case 0xBE: ea = ABS() + y; x = nz = vm_rd(ea & 0xFFFF); continue;
        case 0xA0: y = nz = IMM(); continue;
        case 0xA4: y = nz = vram[IMM()]; continue;
        case 0xB4: y = nz = vram[(IMM() + x) & 0xFF]; continue;
        case 0xAC: ea = ABS(); y = nz = vm_rd(ea); continue;
        case 0xBC: ea = ABS() + x; y = nz = vm_rd(ea & 0xFFFF); continue;
        /* stores */
        case 0x85: vram[IMM()] = (u8)a; continue;
        case 0x95: vram[(IMM() + x) & 0xFF] = (u8)a; continue;
        case 0x8D: ea = ABS(); vm_wr(ea, a); continue;
        case 0x9D: ea = ABS() + x; vm_wr(ea & 0xFFFF, a); continue;
        case 0x99: ea = ABS() + y; vm_wr(ea & 0xFFFF, a); continue;
        case 0x91: b1 = IMM(); vm_wr((ZP16(b1) + y) & 0xFFFF, a); continue;
        case 0x81: b1 = IMM() + x; vm_wr(ZP16(b1), a); continue;
        case 0x86: vram[IMM()] = (u8)x; continue;
        case 0x96: vram[(IMM() + y) & 0xFF] = (u8)x; continue;
        case 0x8E: ea = ABS(); vm_wr(ea, x); continue;
        case 0x84: vram[IMM()] = (u8)y; continue;
        case 0x94: vram[(IMM() + x) & 0xFF] = (u8)y; continue;
        case 0x8C: ea = ABS(); vm_wr(ea, y); continue;
        /* branches */
        #define BR(cond) b1 = VM_PC(pc); pc++; if (cond) pc = (pc + (u32)(int32_t)(int8_t)b1) & 0xFFFF; continue
        case 0x10: BR(!(nz & 0x180)); case 0x30: BR(nz & 0x180); case 0x50: BR(!v); case 0x70: BR(v);
        case 0x90: BR(!c); case 0xB0: BR(c); case 0xD0: BR(nz & 0xFF); case 0xF0: BR(!(nz & 0xFF));
        /* jumps */
        case 0x4C: pc = ABS(); continue;
        case 0x6C: ea = ABS(); pc = vm_rd(ea) | vm_rd((ea & 0xFF00) | ((ea + 1) & 0xFF)) << 8; continue;
        case 0x20: ea = ABS(); t = pc - 1; vram[0x100 | sp] = (u8)(t >> 8); sp = (sp - 1) & 0xFF; vram[0x100 | sp] = (u8)t; sp = (sp - 1) & 0xFF; pc = ea; continue;
        case 0x60: if (sp == sp0) { ret = 0; goto out; }
                   sp = (sp + 1) & 0xFF; pc = vram[0x100 | sp]; sp = (sp + 1) & 0xFF; pc = (pc | (u32)vram[0x100 | sp] << 8) + 1; continue;
        /* implied */
        case 0xAA: x = nz = a; continue; case 0x8A: a = nz = x; continue; case 0xA8: y = nz = a; continue; case 0x98: a = nz = y; continue;
        case 0xBA: x = nz = sp; continue; case 0x9A: sp = x; continue;
        case 0xE8: x = nz = (x + 1) & 0xFF; continue; case 0xC8: y = nz = (y + 1) & 0xFF; continue;
        case 0xCA: x = nz = (x - 1) & 0xFF; continue; case 0x88: y = nz = (y - 1) & 0xFF; continue;
        case 0x18: c = 0; continue; case 0x38: c = 1; continue; case 0xB8: v = 0; continue;
        case 0xEA: case 0x58: case 0x78: case 0xD8: case 0xF8: continue;
        case 0x48: vram[0x100 | sp] = (u8)a; sp = (sp - 1) & 0xFF; continue;
        case 0x68: sp = (sp + 1) & 0xFF; a = nz = vram[0x100 | sp]; continue;
        case 0x08: vram[0x100 | sp] = (u8)(0x30 | c | (v ? 0x40 : 0) | ((nz & 0xFF) ? 0 : 2) | ((nz & 0x180) ? 0x80 : 0)); sp = (sp - 1) & 0xFF; continue;
        case 0x28: sp = (sp + 1) & 0xFF; t = vram[0x100 | sp]; c = t & 1; v = t & 0x40; nz = (t & 2 ? 0 : 1) | (t & 0x80 ? 0x100 : 0); continue;
        case 0x0A: c = a >> 7; a = nz = (a << 1) & 0xFF; continue;
        case 0x2A: t = a << 1 | c; c = t >> 8; a = nz = t & 0xFF; continue;
        case 0x4A: c = a & 1; a = nz = a >> 1; continue;
        case 0x6A: t = a | c << 8; c = a & 1; a = nz = t >> 1; continue;
        default: break;
        }
        /* the rest: work out the operand address, then the operation */
        u32 cc = op >> 5, bb = op >> 2 & 7, aa = op & 3, val;
        if (aa == 1) {
            switch (bb) {
            case 0: b1 = IMM() + x; ea = ZP16(b1); break;
            case 1: ea = IMM(); break;
            case 2: ea = pc; pc++; break;
            case 3: ea = ABS(); break;
            case 4: b1 = IMM(); ea = ZP16(b1) + y; break;
            case 5: ea = (IMM() + x) & 0xFF; break;
            case 6: ea = ABS() + y; break;
            default: ea = ABS() + x; break;
            }
            val = vm_rd(ea & 0xFFFF);
            switch (cc) {
            case 0: a = nz = a | val; continue;
            case 1: a = nz = a & val; continue;
            case 2: a = nz = a ^ val; continue;
            case 7: val ^= 0xFF; /* fall through */
            case 3: t = a + val + c; v = ~(a ^ val) & (a ^ t) & 0x80; c = t >> 8; a = nz = t & 0xFF; continue;
            case 6: t = a - val; c = a >= val; nz = t & 0xFF; continue;
            default: goto bad;
            }
        }
        if (aa == 2) {
            switch (bb) {
            case 1: ea = IMM(); break;
            case 3: ea = ABS(); break;
            case 5: ea = (IMM() + x) & 0xFF; break;
            case 7: ea = ABS() + x; break;
            default: goto bad;
            }
            ea &= 0xFFFF;
            val = vm_rd(ea);
            switch (cc) {
            case 0: c = val >> 7; val <<= 1; break;
            case 1: val = val << 1 | c; c = val >> 8 & 1; break;
            case 2: c = val & 1; val >>= 1; break;
            case 3: val |= c << 8; c = val & 1; val >>= 1; break;
            case 6: val--; break;
            case 7: val++; break;
            default: goto bad;
            }
            nz = val & 0xFF;
            vm_wr(ea, nz);
            continue;
        }
        if (aa == 0) {
            switch (bb) {
            case 0: ea = pc; pc++; break;
            case 1: ea = IMM(); break;
            case 3: ea = ABS(); break;
            default: goto bad;
            }
            val = vm_rd(ea);
            switch (cc) {
            case 1: v = val & 0x40; nz = (val & a ? 1 : 0) | (val & 0x80 ? 0x100 : 0); continue;    /* BIT */
            case 6: t = y; break;
            case 7: t = x; break;
            default: goto bad;
            }
            c = t >= val; nz = (t - val) & 0xFF;
            continue;
        }
        goto bad;
    }
    goto out;
bad:
    ret = -1;
out:
    vm.pc = pc;
    vm.a = (u8)a; vm.x = (u8)x; vm.y = (u8)y; vm.sp = (u8)sp; vm.nz = nz; vm.c = c; vm.v = v;
    return ret;
}
#endif

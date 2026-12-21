/* machine.c - cycle-exact C64 core (CPU 6510 + CIA 6526 + VIC timing + cassette input).
 *
 * Every CPU bus access takes exactly one cycle (all dummy reads/writes of the NMOS 6502 are made),
 * and all devices are clocked once per cycle after the access. Interrupts are polled on every
 * cycle; an instruction takes an interrupt if it was pending at its second-to-last cycle (taken
 * branches without page crossing use their first cycle). VIC DMA halts the CPU on read cycles.
 * CIA timers follow the pipeline documented by W. Lorenz (start +2, load +1 and skip, underflow
 * reload in the same clock, interrupt flag then IRQ pin one clock later on the 6526).
 */
#include "machine.h"
#include <string.h>
#include <stdio.h>

Machine M;
MachineHost H;
NativeHook machine_hooks[65536];
int machine_hooks_off;
long machine_interp_instr;   /* instructions executed by the interpreter (not native) */
void machine_set_hook(u16 addr, NativeHook fn) { machine_hooks[addr] = fn; }

/* ---------------- 6510 port ---------------- */
static const uint32_t *tape; static long tape_n, tape_pos, tape_left; static int tape_play;
static int tape_sense_pressed(void) { return tape != NULL && tape_play; }
static u8 port_effective(void) { return (u8)(M.ram[1] | ~M.ram[0]); }
static int io_on(void) { u8 p = port_effective() & 7; return p != 0 && p != 4; }
static u8 port_read(void) {
    u8 dir = M.ram[0];
    u8 v = (u8)((M.ram[1] | ~dir) & (M.port_out | 0x17));
    if (!(dir & 0x20)) v &= 0xDF;
    if (!(dir & 0x10) && tape_sense_pressed()) v &= 0xEF;
    return v;
}
static void port_write(u16 a, u8 v) {
    M.ram[a] = v;
    M.port_out = (u8)((M.port_out & ~M.ram[0]) | (M.ram[1] & M.ram[0]));
}

/* ---------------- CIA 6526 ---------------- */
enum { CNT0 = 1, CNT1 = 2, LD0 = 4, LD1 = 8 };
/* One clock of a timer. Returns 1 on underflow. */
static int timer_clock(u16 *ctr, u16 latch, u8 *cr, u8 *pipe, int feed) {
    int uf = 0;
    if (*pipe & CNT1) (*ctr)--;
    if (*ctr == 0 && (*pipe & CNT0)) {                 /* zero and another clock waiting: underflow */
        uf = 1; *ctr = latch; *pipe &= ~CNT0;          /* reload, the waiting clock is removed */
        if (*cr & 0x08) { *cr &= ~1; *pipe &= ~(CNT0 | CNT1); feed = 0; }   /* one-shot: stop */
    }
    if (*pipe & LD1) { *ctr = latch; *pipe &= ~CNT0; } /* force load; next clock removed */
    *pipe = (u8)(((*pipe & CNT0) ? CNT1 : 0) | ((*pipe & LD0) ? LD1 : 0) | (feed ? CNT0 : 0));
    return uf;
}
static void cia_clock(Cia *c) {
    int ufa = timer_clock(&c->ta, c->la, &c->cra, &c->pipe_a, (c->cra & 0x21) == 0x01);
    int feedb = 0;
    if (c->crb & 1) {
        int src = (c->crb >> 5) & 3;
        feedb = src == 0 ? 1 : (src == 2 || src == 3) ? ufa : 0;
    }
    int ufb = timer_clock(&c->tb, c->lb, &c->crb, &c->pipe_b, feedb);
    if (ufa) c->icr_data |= 1;
    if (ufb) c->icr_data |= 2;
    if (c->int_pending) { c->int_pending = 0; c->icr_data |= 0x80; c->irq_out = 1; }
    if (!c->irq_out && (c->icr_data & c->icr_mask & 0x1F)) {
        if (M.new_cia) { c->icr_data |= 0x80; c->irq_out = 1; } else c->int_pending = 1;
    }
}
static u8 cia_read(Cia *c, int r, int is1) {
    switch (r & 15) {
    case 0:
        if (is1) { u8 v = 0xFF; if (H.read_joy2) v &= H.read_joy2(M.opc) | 0xE0; return v & (c->pra | ~c->ddra); }
        return (c->pra & c->ddra) | (~c->ddra & 0xFF);
    case 1:
        if (is1) { u8 v = 0xFF; if (H.read_keys) v &= H.read_keys(c->pra | ~c->ddra, M.opc); return v; }
        return 0xFF;
    case 2: return c->ddra; case 3: return c->ddrb;
    case 4: return c->ta & 0xFF; case 5: return c->ta >> 8;
    case 6: return c->tb & 0xFF; case 7: return c->tb >> 8;
    case 8: case 9: case 10: case 11: return c->tod[(r & 15) - 8];
    case 12: return c->sdr;      /* the game's copy-protection check reads CIA2 SDR */
    case 13: { u8 v = c->icr_data; c->icr_data = 0; c->irq_out = 0; c->int_pending = 0; return v; }
    case 14: return c->cra & ~0x10; case 15: return c->crb & ~0x10;
    }
    return 0;
}
static void cia_write(Cia *c, int r, u8 v) {
    switch (r & 15) {
    case 0: c->pra = v; break; case 1: c->prb = v; break;
    case 2: c->ddra = v; break; case 3: c->ddrb = v; break;
    case 4: c->la = (c->la & 0xFF00) | v; break;
    case 5: c->la = (c->la & 0xFF) | (v << 8); if (!(c->cra & 1)) c->pipe_a |= LD1; break;
    case 6: c->lb = (c->lb & 0xFF00) | v; break;
    case 7: c->lb = (c->lb & 0xFF) | (v << 8); if (!(c->crb & 1)) c->pipe_b |= LD1; break;
    case 8: case 9: case 10: case 11: if (!(c->crb & 0x80)) { c->tod[(r & 15) - 8] = v; c->tod_div = 0; } break;
    case 12: c->sdr = v; break;
    case 13: if (v & 0x80) c->icr_mask |= v & 0x1F; else c->icr_mask &= ~v; break;
    case 14: if (v & 0x10) c->pipe_a |= LD0; c->cra = v & ~0x10; break;
    case 15: if (v & 0x10) c->pipe_b |= LD0; c->crb = v & ~0x10; break;
    }
}
/* TOD: BCD, advanced from 50 Hz (PAL mains) */
static u8 bcd_inc(u8 v, u8 wrap) { v++; if ((v & 15) > 9) v = (v & 0xF0) + 0x10; if (v >= wrap) v = 0; return v; }
static void tod_tick(Cia *c) {
    if (++c->tod_div < 5) return;
    c->tod_div = 0;
    c->tod[0] = bcd_inc(c->tod[0] & 15, 10); if (c->tod[0]) return;
    c->tod[1] = bcd_inc(c->tod[1], 0x60); if (c->tod[1]) return;
    c->tod[2] = bcd_inc(c->tod[2], 0x60); if (c->tod[2]) return;
    c->tod[3] = (u8)((c->tod[3] & 0x80) | bcd_inc(c->tod[3] & 0x1F, 0x12));
}

/* ---------------- cassette ---------------- */
void machine_tape_insert(const uint32_t *pulses, long count, long start_index) {
    tape = pulses; tape_n = count; tape_pos = start_index; tape_left = tape_pos < tape_n ? (long)tape[tape_pos] : 0;
    tape_play = 1;
}
void machine_tape_play(int pressed) { tape_play = pressed; }
int machine_tape_motor_on(void) { return !(port_effective() & 0x20); }
long machine_tape_length(void) { return tape_n; }
long machine_tape_position(void) { return tape_pos; }
static void tape_clock(void) {
    if (!tape || !tape_play || tape_pos >= tape_n || (port_effective() & 0x20)) return;
    if (--tape_left <= 0) {
        M.cia1.icr_data |= 0x10;                       /* FLAG on pulse edge */
        if (++tape_pos < tape_n) tape_left += (long)tape[tape_pos];
    }
}

/* ---------------- VIC timing ---------------- */
/* PAL 6569: 63 cycles/line, 312 lines. line_cycle runs 0..62 (= VIC cycle 1..63).
 * Raster IRQ compare in line_cycle 1 of each line (2 for line 0). BA low (CPU halted on reads):
 * badline cycles 12..54 (3 before the 40 c-accesses 15..54), sprite n DMA 3 cycles before its fetch. */
static int sprite_active(int s, int line) {
    if (!((M.vic[0x15] >> s) & 1)) return 0;
    int h = ((M.vic[0x17] >> s) & 1) ? 42 : 21;
    return ((line - M.vic[s * 2 + 1] - 1) & 0xFF) < h;
}
static int ba_low(void) {
    if (!M.dma_enabled) return 0;
    int c = M.line_cycle + 1;             /* VIC cycle number 1..63 */
    if (M.badline && c >= 12 && c <= 54) return 1;
    for (int s = 0; s < 8; s++) {
        int first = s < 3 ? 58 + 2 * s : 2 * s - 5;   /* 58,60,62,1,3,5,7,9 */
        int line = (s < 3) ? M.raster : M.raster - 1;  /* sprites 3-7 fetch at the start of the next line */
        if (!sprite_active(s, (s < 3) ? M.raster + 1 : M.raster)) continue;
        (void)line;
        int d = (c - (first - 3) + 63) % 63;
        if (d <= 4) return 1;
    }
    return 0;
}

static void end_of_line(void) {
    if (H.end_of_line) H.end_of_line(M.raster);
    if (++M.raster >= PAL_LINES) {
        M.raster = 0; M.frame++; tod_tick(&M.cia1); tod_tick(&M.cia2);
        if (H.end_of_frame) H.end_of_frame();
    }
    if (M.raster == 0x30) M.den_latch = (M.vic[0x11] & 0x10) != 0;
    M.badline = M.den_latch && M.raster >= 0x30 && M.raster <= 0xF7 && (M.raster & 7) == (M.vic[0x11] & 7);
}

/* one system clock, after the CPU's access in that clock */
static void clock1(void) {
    M.cycles++;
    cia_clock(&M.cia1); cia_clock(&M.cia2);
    tape_clock();
    if (++M.line_cycle >= PAL_CYCLES_PER_LINE) { M.line_cycle = 0; end_of_line(); }
    /* raster interrupt: in the line's second cycle (line 0: its third), as on a C64. One cycle earlier, stable-raster
     * code that reads $D012 at a line boundary (found in Creatures: LDA $D012 / CMP / BEQ) lands on the wrong side */
    else if (M.line_cycle == 1 + (M.raster == 0) && M.raster == M.irq_line) M.vic_irr |= 1;
    int irq = M.cia1.irq_out || (M.vic_irr & M.vic[0x1A] & 0xF);
    int nmi = M.cia2.irq_out;
    if (nmi && !M.nmi_line_prev) M.nmi_edge = 1;
    M.nmi_line_prev = nmi;
    if (M.ncyc < 16) M.poll[M.ncyc] = (u8)((irq && !M.fi ? 1 : 0) | (M.nmi_edge ? 2 : 0));
    M.ncyc++;
}

/* ---------------- bus ---------------- */
static u8 io_read(u16 a) {
    int r = a & 0xFFF;
    if (r < 0x400) {
        r &= 0x3F;
        switch (r) {
        case 0x11: return (M.vic[0x11] & 0x7F) | ((M.raster & 0x100) >> 1);
        case 0x12: return M.raster & 0xFF;
        case 0x19: return M.vic_irr | 0x70 | ((M.vic_irr & M.vic[0x1A] & 0xF) ? 0x80 : 0);
        case 0x1E: case 0x1F: { u8 v = M.vic[r]; M.vic[r] = 0; return v; }
        }
        return r >= 0x2F ? 0xFF : M.vic[r];
    }
    if (r < 0x800) return 0;
    if (r < 0xC00) return M.colram[r - 0x800] | 0xF0;
    if (r < 0xD00) return cia_read(&M.cia1, r, 1);
    if (r < 0xE00) return cia_read(&M.cia2, r, 0);
    return 0xFF;
}
VicWrite vic_wlog[VIC_WLOG_MAX];
int vic_wlog_n;
/* The ending screen's raster split ($9707-$9719 in the ending file) switches to the picture's bitmap mode,
 * bank, screen and multicolour mode at cycles 31-53 of the picture's first line, so the rest of that line shows
 * one row of half-switched garbage at the picture's top right. Those writes count from the start of their line. */
static int ending_split_write(void) {
    if (M.ram[0x9707] != 0x8D || M.ram[0x9708] != 0x11 || M.ram[0x9709] != 0xD0 ||
        M.ram[0x9719] != 0x8D || M.ram[0x971A] != 0x16 || M.ram[0x971B] != 0xD0) return 0;
    return M.opc == 0x9707 || M.opc == 0x970F || M.opc == 0x9714 || M.opc == 0x9719;
}
static void vic_log(u8 reg, u8 val) {
    if (vic_wlog_n < VIC_WLOG_MAX) {
        VicWrite *w = &vic_wlog[vic_wlog_n++];
        w->cycle = ending_split_write() ? 0 : (u8)(M.line_cycle + 1); w->reg = reg; w->val = val;
    }
}
static void io_write(u16 a, u8 v) {
    int r = a & 0xFFF;
    if (r < 0x400) {
        r &= 0x3F; M.vic[r] = v;
        if (r == 0x11 || r == 0x16 || r == 0x18 || (r >= 0x20 && r <= 0x23)) vic_log((u8)r, v);
        if (r == 0x12) M.irq_line = (M.irq_line & 0x100) | v;
        if (r == 0x11) M.irq_line = (M.irq_line & 0xFF) | ((v & 0x80) << 1);
        if (r == 0x19) M.vic_irr &= ~v & 0xF;
        return;
    }
    if (r < 0x800) { r &= 0x1F; M.sid[r] = v; if (H.sid_write) H.sid_write(r, v, M.cycles); return; }
    if (r < 0xC00) { M.colram[r - 0x800] = v & 0x0F; return; }
    if (r < 0xD00) { cia_write(&M.cia1, r, v); return; }
    if (r < 0xE00) {
        cia_write(&M.cia2, r, v);
        if ((r & 0xF) == 0 || (r & 0xF) == 2) vic_log(0x40, (u8)(3 - ((M.cia2.pra | ~M.cia2.ddra) & 3)));
        return;
    }
}
/* untimed accesses (used by native code and tools) */
u8 bus_read(u16 a) {
    if (a == 1) return port_read();
    if (a >= 0xD000 && a < 0xE000 && io_on()) return io_read(a);
    return M.ram[a];
}
void bus_write(u16 a, u8 v) {
    if (a < 2) { port_write(a, v); return; }
    if (a >= 0xD000 && a < 0xE000 && io_on()) { io_write(a, v); return; }
    M.ram[a] = v;
}
/* timed accesses: one cycle each; reads wait while the VIC holds the bus */
static u8 rd(u16 a) { while (ba_low()) clock1(); u8 v = bus_read(a); clock1(); return v; }
u8 *machine_exec_trace;    /* optional: set to a 64K array; executed opcode addresses are marked */
FILE *machine_trace_out; long machine_trace_frame = -1;
void machine_trace_ins(int kind) {
    if (machine_trace_out && (long)M.frame >= machine_trace_frame)
        fprintf(machine_trace_out, "%c %llu %04X a%02X x%02X y%02X s%02X p%d%d%d%d%d%d\n", kind, (unsigned long long)M.cycles, M.opc, M.a, M.x, M.y, M.sp, M.fn, M.fv, M.fd, M.fi, M.fz, M.fc);
}
u8 *machine_exec_image;    /* optional: 64K array; the bytes of each executed instruction are copied here */
unsigned long machine_exec_conflicts; /* times an address was executed holding a different opcode than recorded */
u8 *machine_write_trace;   /* optional: set to a 64K array; CPU writes mark the address */
void (*machine_write_observer)(u16 a, u8 v);
u16 *machine_write_pc;     /* optional debug: 64K array; the instruction address of the last CPU write to each byte */
unsigned long *machine_write_pc_count; /* optional debug: 64K counters, writes made by the instruction at each address */
static void wr(u16 a, u8 v) {
    if (machine_write_trace) machine_write_trace[a] = 1;
    if (machine_write_pc) machine_write_pc[a] = M.opc;
    if (machine_write_pc_count) machine_write_pc_count[M.opc]++;
    if (machine_write_observer) machine_write_observer(a, v);
    bus_write(a, v); clock1();
}

/* ---------------- CPU ---------------- */
void cpu_push(u8 v) { M.ram[0x100 + M.sp--] = v; }
u8 cpu_pop(void) { return M.ram[0x100 + ++M.sp]; }
void machine_rts(void) { u8 lo = cpu_pop(), hi = cpu_pop(); M.pc = (u16)(((hi << 8) | lo) + 1); }
static u8 getP(int b) { return (M.fn<<7)|(M.fv<<6)|0x20|(b<<4)|(M.fd<<3)|(M.fi<<2)|(M.fz<<1)|M.fc; }
static void setP(u8 p) { M.fn=p>>7&1; M.fv=p>>6&1; M.fd=p>>3&1; M.fi=p>>2&1; M.fz=p>>1&1; M.fc=p&1; }
static u8 nz(u8 v) { M.fz = v == 0; M.fn = v >> 7; return v; }
static void push(u8 v) { wr(0x100 + M.sp, v); M.sp--; }
static u8 pull(void) { M.sp++; return rd(0x100 + M.sp); }

static void adc(u8 v) {
    u8 A = M.a;
    if (M.fd) {
        int lo = (A & 15) + (v & 15) + M.fc, hi = (A >> 4) + (v >> 4);
        if (lo > 9) { lo += 6; hi++; }
        M.fz = ((A + v + M.fc) & 0xFF) == 0; M.fn = (hi << 4 >> 7) & 1;
        M.fv = (((A ^ (hi << 4)) & ~(A ^ v)) & 0x80) != 0;
        if (hi > 9) hi += 6;
        M.fc = hi > 15; M.a = ((hi << 4) | (lo & 15)) & 0xFF;
    } else { int r = A + v + M.fc; M.fv = ((A ^ r) & (v ^ r) & 0x80) != 0; M.fc = r >> 8; M.a = nz(r); }
}
static void sbc(u8 v) {
    u8 A = M.a;
    if (M.fd) {
        int r = A - v - !M.fc, lo = (A & 15) - (v & 15) - !M.fc, hi = (A >> 4) - (v >> 4);
        if (lo < 0) { lo -= 6; hi--; }
        if (hi < 0) hi -= 6;
        M.fv = ((A ^ r) & (A ^ v) & 0x80) != 0; M.fc = r >= 0; nz(r & 0xFF);
        M.a = ((hi << 4) | (lo & 15)) & 0xFF;
    } else adc(v ^ 0xFF);
}
static void cmp(u8 r, u8 v) { int t = r - v; M.fc = t >= 0; nz(t); }
/* exported for native routines: exact 6502 flag behaviour (incl. decimal mode) */
void cpu_adc(u8 v) { adc(v); }
void cpu_sbc(u8 v) { sbc(v); }
void cpu_cmp(u8 r, u8 v) { cmp(r, v); }
u8 cpu_nz(u8 v) { return nz(v); }

/* interrupt sequence: 7 cycles */
static void do_interrupt(int nmi_or_irq_brk /* 0 irq, 1 nmi */) {
    rd(M.pc); rd(M.pc);
    push(M.pc >> 8); push(M.pc & 0xFF);
    int use_nmi = nmi_or_irq_brk || M.nmi_edge;          /* NMI can hijack an IRQ sequence */
    push(getP(0)); M.fi = 1;
    if (use_nmi) M.nmi_edge = 0;
    u16 v = use_nmi ? 0xFFFA : 0xFFFE;
    u8 lo = rd(v); u8 hi = rd(v + 1);
    M.pc = (u16)(lo | (hi << 8));
}

/* rotate through carry (used by ROL/ROR and the RLA/RRA combinations) */
static inline u8 rol8(u8 t) { u8 c = M.fc; M.fc = t >> 7; return (u8)((t << 1) | c); }
static inline u8 ror8(u8 t) { u8 c = M.fc; M.fc = t & 1; return (u8)((t >> 1) | (c << 7)); }

/* addressing helpers (each access = 1 cycle) */
#define FETCH() rd(M.pc++)
int cpu_step(void) {
    uint64_t c0 = M.cycles;
    if (M.take_nmi || M.take_irq) {
        int n = M.take_nmi; M.take_nmi = M.take_irq = 0; M.ncyc = 0;
        M.opc = M.pc;
        if (machine_trace_out) machine_trace_ins(n ? 'N' : 'Q');
        do_interrupt(n);
        return (int)(M.cycles - c0);
    }
    if (!machine_hooks_off && machine_hooks[M.pc]) {
        M.opc = M.pc;
        M.ncyc = 0;   /* a new instruction: its interrupt poll must not see the cycles of an interrupt just taken */
        int n = machine_hooks[M.pc]();
        for (int i = 0; i < n; i++) clock1();
        M.ncyc = 0;
        /* interrupts that became due while untimed native code ran are taken now
         * (recompiled code returns 0: it advanced time itself and already decided interrupts exactly) */
        if (n > 0 && !M.irq_inhibit) {
            if (M.nmi_edge) M.take_nmi = 1;
            else if (!M.fi && (M.cia1.irq_out || (M.vic_irr & M.vic[0x1A] & 0xF))) M.take_irq = 1;
        }
        return n;
    }
    M.ncyc = 0;
    machine_interp_instr++;
    u16 opc = M.opc = M.pc;
    if (machine_exec_image) {
        if (machine_exec_trace && machine_exec_trace[opc] && machine_exec_image[opc] != M.ram[opc]) machine_exec_conflicts++;
        else for (int k = 0; k < 3; k++) machine_exec_image[(u16)(opc + k)] = M.ram[(u16)(opc + k)];
    }
    if (machine_exec_trace) machine_exec_trace[opc] = 1;
    if (machine_trace_out) machine_trace_ins('I');
    u8 op = FETCH();
    u16 ad = 0, t16; u8 t, lo, hi;
    int poll_at = -1;   /* override for taken branches without page crossing */
    #define IMM   ad = M.pc++;
    #define ZP    ad = FETCH();
    #define ZPX   { u8 z = FETCH(); rd(z); ad = (u8)(z + M.x); }
    #define ZPY   { u8 z = FETCH(); rd(z); ad = (u8)(z + M.y); }
    #define ABS   { lo = FETCH(); hi = FETCH(); ad = lo | (hi << 8); }
    /* indexed read: extra cycle only on page cross */
    #define ABXR  { lo = FETCH(); hi = FETCH(); t16 = (u16)(lo + M.x); ad = (u16)((hi << 8) + t16); if (t16 > 0xFF) rd((u16)((hi << 8) | (t16 & 0xFF))); }
    #define ABYR  { lo = FETCH(); hi = FETCH(); t16 = (u16)(lo + M.y); ad = (u16)((hi << 8) + t16); if (t16 > 0xFF) rd((u16)((hi << 8) | (t16 & 0xFF))); }
    /* indexed write / RMW: always the dummy read */
    #define ABXW  { lo = FETCH(); hi = FETCH(); t16 = (u16)(lo + M.x); ad = (u16)((hi << 8) + t16); rd((u16)((hi << 8) | (t16 & 0xFF))); }
    #define ABYW  { lo = FETCH(); hi = FETCH(); t16 = (u16)(lo + M.y); ad = (u16)((hi << 8) + t16); rd((u16)((hi << 8) | (t16 & 0xFF))); }
    #define IZX   { u8 z = FETCH(); rd(z); z = (u8)(z + M.x); lo = rd(z); hi = rd((u8)(z + 1)); ad = lo | (hi << 8); }
    #define IZYR  { u8 z = FETCH(); lo = rd(z); hi = rd((u8)(z + 1)); t16 = (u16)(lo + M.y); ad = (u16)((hi << 8) + t16); if (t16 > 0xFF) rd((u16)((hi << 8) | (t16 & 0xFF))); }
    #define IZYW  { u8 z = FETCH(); lo = rd(z); hi = rd((u8)(z + 1)); t16 = (u16)(lo + M.y); ad = (u16)((hi << 8) + t16); rd((u16)((hi << 8) | (t16 & 0xFF))); }
    #define RD    rd(ad)
    #define RMW(expr) { t = rd(ad); wr(ad, t); t = (u8)(expr); wr(ad, t); }
    #define IMPL  rd(M.pc);
    switch (op) {
    /* loads */
    case 0xA9: IMM M.a = nz(RD); break; case 0xA5: ZP M.a = nz(RD); break; case 0xB5: ZPX M.a = nz(RD); break;
    case 0xAD: ABS M.a = nz(RD); break; case 0xBD: ABXR M.a = nz(RD); break; case 0xB9: ABYR M.a = nz(RD); break;
    case 0xA1: IZX M.a = nz(RD); break; case 0xB1: IZYR M.a = nz(RD); break;
    case 0xA2: IMM M.x = nz(RD); break; case 0xA6: ZP M.x = nz(RD); break; case 0xB6: ZPY M.x = nz(RD); break;
    case 0xAE: ABS M.x = nz(RD); break; case 0xBE: ABYR M.x = nz(RD); break;
    case 0xA0: IMM M.y = nz(RD); break; case 0xA4: ZP M.y = nz(RD); break; case 0xB4: ZPX M.y = nz(RD); break;
    case 0xAC: ABS M.y = nz(RD); break; case 0xBC: ABXR M.y = nz(RD); break;
    /* stores */
    case 0x85: ZP wr(ad, M.a); break; case 0x95: ZPX wr(ad, M.a); break; case 0x8D: ABS wr(ad, M.a); break;
    case 0x9D: ABXW wr(ad, M.a); break; case 0x99: ABYW wr(ad, M.a); break;
    case 0x81: IZX wr(ad, M.a); break; case 0x91: IZYW wr(ad, M.a); break;
    case 0x86: ZP wr(ad, M.x); break; case 0x96: ZPY wr(ad, M.x); break; case 0x8E: ABS wr(ad, M.x); break;
    case 0x84: ZP wr(ad, M.y); break; case 0x94: ZPX wr(ad, M.y); break; case 0x8C: ABS wr(ad, M.y); break;
    /* ALU */
    #define ALU(base, body) \
      case base+0x09: IMM body; break; case base+0x05: ZP body; break; case base+0x15: ZPX body; break; case base+0x0D: ABS body; break; \
      case base+0x1D: ABXR body; break; case base+0x19: ABYR body; break; case base+0x01: IZX body; break; case base+0x11: IZYR body; break;
    ALU(0x00, M.a = nz(M.a | RD))
    ALU(0x20, M.a = nz(M.a & RD))
    ALU(0x40, M.a = nz(M.a ^ RD))
    ALU(0x60, adc(RD))
    ALU(0xC0, cmp(M.a, RD))
    ALU(0xE0, sbc(RD))
    case 0xEB: IMM sbc(RD); break;
    case 0xE0: IMM cmp(M.x, RD); break; case 0xE4: ZP cmp(M.x, RD); break; case 0xEC: ABS cmp(M.x, RD); break;
    case 0xC0: IMM cmp(M.y, RD); break; case 0xC4: ZP cmp(M.y, RD); break; case 0xCC: ABS cmp(M.y, RD); break;
    case 0x24: ZP t = RD; M.fz = !(M.a & t); M.fn = t >> 7; M.fv = t >> 6 & 1; break;
    case 0x2C: ABS t = RD; M.fz = !(M.a & t); M.fn = t >> 7; M.fv = t >> 6 & 1; break;
    /* shifts / RMW */
    #define SHIFTS(base, accexpr, memexpr) \
      case base+0x0A: IMPL accexpr; break; case base+0x06: ZP RMW(memexpr); break; case base+0x16: ZPX RMW(memexpr); break; \
      case base+0x0E: ABS RMW(memexpr); break; case base+0x1E: ABXW RMW(memexpr); break;
    SHIFTS(0x00, { M.fc = M.a >> 7; M.a = nz(M.a << 1); }, (M.fc = t >> 7, nz(t << 1)))
    SHIFTS(0x20, { u8 c = M.fc; M.fc = M.a >> 7; M.a = nz((M.a << 1) | c); }, nz(rol8(t)))
    SHIFTS(0x40, { M.fc = M.a & 1; M.a = nz(M.a >> 1); }, (M.fc = t & 1, nz(t >> 1)))
    SHIFTS(0x60, { u8 c = M.fc; M.fc = M.a & 1; M.a = nz((M.a >> 1) | (c << 7)); }, nz(ror8(t)))
    case 0xC6: ZP RMW(nz(t - 1)); break; case 0xD6: ZPX RMW(nz(t - 1)); break; case 0xCE: ABS RMW(nz(t - 1)); break; case 0xDE: ABXW RMW(nz(t - 1)); break;
    case 0xE6: ZP RMW(nz(t + 1)); break; case 0xF6: ZPX RMW(nz(t + 1)); break; case 0xEE: ABS RMW(nz(t + 1)); break; case 0xFE: ABXW RMW(nz(t + 1)); break;
    /* register / flag ops (2 cycles) */
    case 0xAA: IMPL M.x = nz(M.a); break; case 0x8A: IMPL M.a = nz(M.x); break; case 0xA8: IMPL M.y = nz(M.a); break; case 0x98: IMPL M.a = nz(M.y); break;
    case 0xBA: IMPL M.x = nz(M.sp); break; case 0x9A: IMPL M.sp = M.x; break;
    case 0xE8: IMPL M.x = nz(M.x + 1); break; case 0xCA: IMPL M.x = nz(M.x - 1); break; case 0xC8: IMPL M.y = nz(M.y + 1); break; case 0x88: IMPL M.y = nz(M.y - 1); break;
    case 0x18: IMPL M.fc = 0; break; case 0x38: IMPL M.fc = 1; break; case 0x58: IMPL M.fi = 0; break; case 0x78: IMPL M.fi = 1; break;
    case 0xD8: IMPL M.fd = 0; break; case 0xF8: IMPL M.fd = 1; break; case 0xB8: IMPL M.fv = 0; break; case 0xEA: IMPL break;
    /* stack */
    case 0x48: IMPL push(M.a); break; case 0x08: IMPL push(getP(1)); break;
    case 0x68: IMPL rd(0x100 + M.sp); M.a = nz(pull()); break;
    case 0x28: IMPL rd(0x100 + M.sp); setP(pull()); break;
    /* branches */
    #define BR(cond) { s8 o = (s8)FETCH(); if (cond) { rd(M.pc); u16 n = (u16)(M.pc + o); \
        if ((n ^ M.pc) & 0xFF00) rd((u16)((M.pc & 0xFF00) | (n & 0xFF))); else poll_at = 0; M.pc = n; } }
    case 0x10: BR(!M.fn); break; case 0x30: BR(M.fn); break; case 0x50: BR(!M.fv); break; case 0x70: BR(M.fv); break;
    case 0x90: BR(!M.fc); break; case 0xB0: BR(M.fc); break; case 0xD0: BR(!M.fz); break; case 0xF0: BR(M.fz); break;
    /* jumps */
    case 0x4C: lo = FETCH(); hi = FETCH(); M.pc = lo | (hi << 8); break;
    case 0x6C: { ABS u16 h2 = (ad & 0xFF00) | ((ad + 1) & 0xFF); lo = rd(ad); hi = rd(h2); M.pc = lo | (hi << 8); } break;
    case 0x20: lo = FETCH(); rd(0x100 + M.sp); push(M.pc >> 8); push(M.pc & 0xFF); hi = rd(M.pc); M.pc = lo | (hi << 8); break;
    case 0x60: IMPL rd(0x100 + M.sp); lo = pull(); hi = pull(); M.pc = (u16)(lo | (hi << 8)); rd(M.pc); M.pc++; break;
    case 0x40: IMPL rd(0x100 + M.sp); setP(pull()); lo = pull(); hi = pull(); M.pc = lo | (hi << 8); break;
    case 0x00: FETCH(); push(M.pc >> 8); push(M.pc & 0xFF); push(getP(1)); M.fi = 1;
               { int n = M.nmi_edge; if (n) M.nmi_edge = 0; u16 v = n ? 0xFFFA : 0xFFFE; lo = rd(v); hi = rd(v + 1); M.pc = lo | (hi << 8); } break;
    /* undocumented: NOPs, LAX, SAX, DCP, ISC, SLO, RLA, SRE, RRA, ANC, ALR, ARR, SBX */
    case 0x1A: case 0x3A: case 0x5A: case 0x7A: case 0xDA: case 0xFA: IMPL break;
    case 0x80: case 0x82: case 0x89: case 0xC2: case 0xE2: IMM RD; break;
    case 0x04: case 0x44: case 0x64: ZP RD; break;
    case 0x14: case 0x34: case 0x54: case 0x74: case 0xD4: case 0xF4: ZPX RD; break;
    case 0x0C: ABS RD; break;
    case 0x1C: case 0x3C: case 0x5C: case 0x7C: case 0xDC: case 0xFC: ABXR RD; break;
    case 0xA7: ZP M.a = M.x = nz(RD); break; case 0xB7: ZPY M.a = M.x = nz(RD); break;
    case 0xAF: ABS M.a = M.x = nz(RD); break; case 0xBF: ABYR M.a = M.x = nz(RD); break;
    case 0xA3: IZX M.a = M.x = nz(RD); break; case 0xB3: IZYR M.a = M.x = nz(RD); break;
    case 0x87: ZP wr(ad, M.a & M.x); break; case 0x97: ZPY wr(ad, M.a & M.x); break;
    case 0x8F: ABS wr(ad, M.a & M.x); break; case 0x83: IZX wr(ad, M.a & M.x); break;
    #define RMWOPS(base, expr, after) \
      case base+0x07: ZP RMW(expr); after; break; case base+0x17: ZPX RMW(expr); after; break; case base+0x0F: ABS RMW(expr); after; break; \
      case base+0x1F: ABXW RMW(expr); after; break; case base+0x1B: ABYW RMW(expr); after; break; case base+0x03: IZX RMW(expr); after; break; \
      case base+0x13: IZYW RMW(expr); after; break;
    RMWOPS(0xC0, t - 1, cmp(M.a, t))                                                        /* DCP */
    RMWOPS(0xE0, t + 1, sbc(t))                                                             /* ISC */
    RMWOPS(0x00, (M.fc = t >> 7, t << 1), M.a = nz(M.a | t))                                /* SLO */
    RMWOPS(0x20, rol8(t), M.a = nz(M.a & t))         /* RLA */
    RMWOPS(0x40, (M.fc = t & 1, t >> 1), M.a = nz(M.a ^ t))                                 /* SRE */
    RMWOPS(0x60, ror8(t), adc(t))              /* RRA */
    case 0x0B: case 0x2B: IMM M.a = nz(M.a & RD); M.fc = M.fn; break;                       /* ANC */
    case 0x4B: IMM M.a &= RD; M.fc = M.a & 1; M.a = nz(M.a >> 1); break;                    /* ALR */
    case 0xCB: IMM { int r = (M.a & M.x) - RD; M.fc = r >= 0; M.x = nz((u8)r); } break;     /* SBX */
    default:
        M.pc = opc; M.unknown_ops++;
        if (H.trap) H.trap("illegal opcode", opc);
        return -1;
    }
    /* interrupt decision: sample from the second-to-last cycle (first cycle for taken short branches) */
    int idx = poll_at >= 0 ? poll_at : M.ncyc - 2;
    if (idx < 0) idx = 0;
    if (idx > 15) idx = 15;
    u8 s = M.poll[idx];
    if (!M.irq_inhibit) { if (s & 2) M.take_nmi = 1; else if (s & 1) M.take_irq = 1; }
    return (int)(M.cycles - c0);
}

void machine_clock(int cycles) { (void)cycles; }   /* time advances inside cpu_step */
void machine_tick(void) { clock1(); }             /* one system clock (used by native code to stay in sync) */
/* exact bus cycles for native code: identical to the interpreter's rd()/wr() */
u8 machine_cycle_read(u16 a) { return rd(a); }
void machine_cycle_write(u16 a, u8 v) { wr(a, v); }
void machine_cycle_fetch(void) { while (ba_low()) clock1(); clock1(); }   /* read cycle without side effects */
/* end of a native instruction: same interrupt decision as cpu_step (poll at 2nd-to-last cycle, or first for
 * taken branches without page cross). Returns 1 if an interrupt will be taken before the next instruction. */
int machine_end_instruction(int first_cycle_poll) {
    int idx = first_cycle_poll ? 0 : M.ncyc - 2;
    if (idx < 0) idx = 0;
    if (idx > 15) idx = 15;
    u8 s = M.poll[idx];
    M.ncyc = 0;
    if (M.irq_inhibit) return 0;
    if (s & 2) { M.take_nmi = 1; return 1; }
    if (s & 1) { M.take_irq = 1; return 1; }
    return 0;
}
int machine_io_visible(u16 a) { return a >= 0xD000 && a < 0xE000 && io_on(); }

int machine_run_frame(void) {
    uint64_t f = M.frame;
    while (M.frame == f) { int n = cpu_step(); if (n < 0) return n; }
    return 0;
}

void machine_reset(void) {
    memset(&M, 0, sizeof M);
    M.sp = 0xFF; M.fi = 1; M.ram[0] = 0x2F; M.ram[1] = 0x37;
    M.port_out = 0x37;
    M.dma_enabled = 1;
    M.cia1.ddra = 0xFF; M.cia1.pra = 0x7F; M.cia2.ddra = 0x3F; M.cia2.pra = 0x17;
    M.cia1.ta = M.cia1.tb = M.cia2.ta = M.cia2.tb = 0xFFFF;
    M.cia1.la = M.cia1.lb = M.cia2.la = M.cia2.lb = 0xFFFF;
    tape = NULL;
}

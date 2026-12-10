/* machine.h - the C64 runtime the port runs on.
 *
 * Unported game code is interpreted by the 6502 core; ported routines are native C functions
 * registered in the hook table and called when the interpreter reaches their address.
 * There are no ROM images: the game runs with all ROMs banked out ($01=$35).
 */
#ifndef FLIMBO_MACHINE_H
#define FLIMBO_MACHINE_H
#include <stdint.h>
#include <stddef.h>

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int8_t s8;

#define PAL_CYCLES_PER_LINE 63
#define PAL_LINES 312
#define PAL_CYCLES_PER_FRAME (PAL_CYCLES_PER_LINE * PAL_LINES)
#define PAL_CPU_HZ 985248

typedef struct {
    u16 ta, tb, la, lb;      /* counters, latches */
    u8 cra, crb, icr_mask, icr_data;
    u8 pra, prb, ddra, ddrb;
    u8 tod[4], sdr;          /* TOD (10ths, sec, min, hr; BCD) and serial data register */
    int tod_div;
    u8 pipe_a, pipe_b;       /* timer pipelines (see machine.c: CNT0/CNT1/LD0/LD1) */
    u8 int_pending, irq_out; /* interrupt assert pipeline; irq_out = IRQ/NMI pin active */
} Cia;

typedef struct {
    /* CPU */
    u16 pc; u8 a, x, y, sp;
    u8 fc, fz, fi, fd, fv, fn;
    u16 opc;                 /* address of instruction being executed */
    uint64_t cycles;
    /* memory */
    u8 ram[65536];
    u8 colram[1024];
    u8 vic[64];
    u8 sid[32];
    Cia cia1, cia2;
    /* VIC timing */
    int raster, line_cycle, irq_line;
    u8 vic_irr;
    uint64_t frame;
    int nmi_prev;
    u8 port_out;             /* 6510 port: last value driven on each pin (keeps level after switching to input) */
    int dma_enabled;         /* model VIC-II cycle stealing (badlines, sprites); default on */
    int new_cia;             /* 0 = 6526 (interrupt one cycle after flag), 1 = 8521 */
    u8 poll[16]; int ncyc;   /* per-cycle interrupt poll samples within the current instruction */
    int take_irq, take_nmi, nmi_edge, nmi_line_prev;
    int den_latch, badline;
    int irq_inhibit;         /* verification replay: do not service interrupts */
    /* stats */
    long unknown_ops;
} Machine;

extern Machine M;

/* Writes to the VIC's display registers ($D011, $D016, $D018, $D020-$D023) and to the VIC bank ($DD00/$DD02)
 * during the current raster line, with the VIC cycle (1..63) they happened in. The renderer draws each
 * character cell with the registers as they were when the VIC fetched it, as a C64 does: a game that switches
 * bank or charset just after the last fetch of a line (Flimbo's Quest's status panel) keeps that line intact. */
typedef struct { u8 cycle, reg, val; } VicWrite;   /* reg 0x40: the VIC bank, val 0..3 */
#define VIC_WLOG_MAX 32
extern VicWrite vic_wlog[VIC_WLOG_MAX];
extern int vic_wlog_n;

/* Host callbacks (set by the app; all optional) */
typedef struct {
    /* joystick port 2 read; pc = instruction doing the read (lets the port pick the input context) */
    u8 (*read_joy2)(u16 pc);
    /* keyboard: return active-low row bits for the given active-low column select */
    u8 (*read_keys)(u8 column_select, u16 pc);
    void (*sid_write)(u8 reg, u8 val, uint64_t cycle);
    void (*end_of_line)(int raster);       /* called after each raster line completes */
    void (*end_of_frame)(void);
    void (*trap)(const char *why, u16 pc); /* illegal opcode / ROM call */
} MachineHost;
extern MachineHost H;

/* Native routine hooks: called when the interpreter is about to execute `addr`.
 * The hook does the routine's work and returns the number of cycles to account for;
 * it must leave M.pc where execution continues (machine_rts() for a subroutine). */
typedef int (*NativeHook)(void);
void machine_set_hook(u16 addr, NativeHook fn);
extern NativeHook machine_hooks[65536];
extern int machine_hooks_off;
extern long machine_interp_instr;          /* verification replay: interpret everything */

void machine_reset(void);
u8   bus_read(u16 a);
void bus_write(u16 a, u8 v);
int  cpu_step(void);                   /* one instruction (or hook); returns cycles, <0 on trap */
int  machine_run_frame(void);          /* until next frame boundary; returns 0 or <0 on trap */
void machine_clock(int cycles);
void machine_tick(void);
int  machine_io_visible(u16 a);
u8   machine_cycle_read(u16 a);
void machine_cycle_write(u16 a, u8 v);
void machine_cycle_fetch(void);
int  machine_end_instruction(int first_cycle_poll);        /* advance VIC/CIA timing and raise interrupts */

/* Cassette: pulse lengths in CPU cycles. Each pulse end raises CIA1 FLAG (ICR bit 4).
 * The tape only moves while the motor is on ($01 bit 5 = 0); PLAY is reported pressed ($01 bit 4 = 0). */
void machine_tape_insert(const uint32_t *pulses, long count, long start_index);
long machine_tape_position(void);
void machine_tape_play(int pressed);   /* PLAY (1) / STOP (0) */
int  machine_tape_motor_on(void);
long machine_tape_length(void);
extern u8 *machine_write_trace;
#include <stdio.h>
extern FILE *machine_trace_out; extern long machine_trace_frame;   /* debug: instruction trace from a frame on */
void machine_trace_ins(int kind);
extern void (*machine_write_observer)(u16 a, u8 v);   /* optional: sees every CPU write (changes nothing) */
extern u16 *machine_write_pc; extern unsigned long *machine_write_pc_count;   /* debug write attribution */
extern u8 *machine_exec_image;         /* optional: instruction bytes as executed (64K) */
extern unsigned long machine_exec_conflicts;
extern u8 *machine_exec_trace;         /* optional opcode-execution tracker (64K flags) */        /* optional CPU write tracker (64K flags) */

/* helpers for native code */
void cpu_push(u8 v);
u8   cpu_pop(void);
void machine_rts(void);
void cpu_adc(u8 v); void cpu_sbc(u8 v); void cpu_cmp(u8 r, u8 v); u8 cpu_nz(u8 v);
static inline u16 ram16(u16 a) { return M.ram[a] | (M.ram[(u16)(a + 1)] << 8); }
#endif

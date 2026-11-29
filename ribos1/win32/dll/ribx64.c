/* RibOS - ribx64.dll: runs x64 (Intel/AMD 64-bit) Windows programs on an
 * ARM64 processor, the way Windows on ARM does: by emulating the x64
 * instructions.
 *
 * The kernel loads an x64 program's own code into memory that ARM64 code
 * may not execute. Whenever ARM64 code jumps there (kernel32 starting the
 * program, user32 calling a window procedure, the C library calling an
 * atexit function ...), the processor faults and the kernel sends it here,
 * to RibX64Enter, with the target in x16 and the arguments still in their
 * registers. The interpreter then runs the x64 code until it returns.
 *
 * When x64 code calls something outside its own images (an imported
 * function in kernel32, user32 ... which are ARM64 DLLs), the interpreter
 * calls it natively: the first four arguments go from rcx, rdx, r8, r9 to
 * x0-x3 (and xmm0-3 to d0-d3), the rest from the x64 stack to x4-x7 and the
 * ARM64 stack; the result comes back in rax (and xmm0).
 *
 * It covers what C compilers produce: the integer instructions, string
 * instructions, and SSE and SSE2 (x64 does floating point with SSE). The x87
 * floating point unit, AVX and system instructions are not there; meeting
 * one ends the program with a message saying which. */
#include "w32.h"
#include <stdbool.h>

#define MAGIC_RET 0x00007FFEDEAD0000ULL     /* "return to ARM64" */
#define STACK_SIZE (1u << 20)

enum { RAX, RCX, RDX, RBX, RSP, RBP, RSI, RDI };
#define CF 0x001
#define PF 0x004
#define AF 0x010
#define ZF 0x040
#define SF 0x080
#define DF 0x400
#define OF 0x800

typedef union { uint8_t b[16]; uint16_t w[8]; uint32_t d[4]; uint64_t q[2]; int8_t sb[16]; int16_t sw[8];
                int32_t sd[4]; int64_t sq[2]; float f[4]; double df[2]; } xmm_t;

typedef struct {
    uint64_t r[16];
    uint64_t rip, flags;
    xmm_t x[16];
    uint32_t mxcsr;
    uint64_t gs, fs;
    uint64_t lo, hi;                /* the x64 images */
    bool ready;
} cpu_t;

/* each thread has its own x64 registers, found through its TEB (x18) */
#define TEB_CPU 0x1F00
static inline cpu_t *cpu_get(void)
{
    uint64_t teb;
    __asm__("mov %0, x18" : "=r"(teb));
    return *(cpu_t **)(teb + TEB_CPU);
}
#define cpu (*cpu_get())

/* the instruction being decoded */
typedef struct {
    const uint8_t *ip;
    uint64_t start;
    int rex, opsize, rep, seg, addr32, lock;
    /* ModRM */
    int mod, reg, rm;
    uint64_t ea;
    bool has_ea, rip_rel;
    int32_t disp;
} ins_t;

ribos_pe_start_t *WINAPI RibGetStart(void);

/* ---- going between ARM64 and x64 --------------------------------------------- */

uint64_t native_invoke(uint64_t fn, const uint64_t *xa, const double *da, const uint64_t *sa, double *dret);
__asm__(
    ".text\n.globl native_invoke\n"
    "native_invoke:\n"
    "    stp x29, x30, [sp, #-32]!\n"
    "    mov x29, sp\n"
    "    str x4, [sp, #16]\n"
    "    sub sp, sp, #64\n"
    "    ldp x9, x10, [x3]\n      stp x9, x10, [sp]\n"
    "    ldp x9, x10, [x3, #16]\n stp x9, x10, [sp, #16]\n"
    "    ldp x9, x10, [x3, #32]\n stp x9, x10, [sp, #32]\n"
    "    ldp x9, x10, [x3, #48]\n stp x9, x10, [sp, #48]\n"
    "    mov x16, x0\n"
    "    ldp d0, d1, [x2]\n    ldp d2, d3, [x2, #16]\n"
    "    ldp d4, d5, [x2, #32]\n    ldp d6, d7, [x2, #48]\n"
    "    mov x17, x1\n"
    "    ldp x0, x1, [x17]\n    ldp x2, x3, [x17, #16]\n"
    "    ldp x4, x5, [x17, #32]\n    ldp x6, x7, [x17, #48]\n"
    "    blr x16\n"
    "    add sp, sp, #64\n"
    "    ldr x9, [sp, #16]\n"
    "    str d0, [x9]\n"
    "    ldp x29, x30, [sp], #32\n"
    "    ret\n"
    ".globl RibX64Enter\n"
    "RibX64Enter:\n"
    "    stp x29, x30, [sp, #-160]!\n"
    "    mov x29, sp\n"
    "    stp x0, x1, [sp, #16]\n    stp x2, x3, [sp, #32]\n"
    "    stp x4, x5, [sp, #48]\n    stp x6, x7, [sp, #64]\n"
    "    stp d0, d1, [sp, #80]\n    stp d2, d3, [sp, #96]\n"
    "    stp d4, d5, [sp, #112]\n   stp d6, d7, [sp, #128]\n"
    "    mov x0, x16\n"
    "    add x1, sp, #16\n"
    "    add x2, sp, #80\n"
    "    add x3, sp, #160\n"
    "    add x4, sp, #144\n"
    "    bl x64_callback\n"
    "    ldr d0, [sp, #144]\n"
    "    ldp x29, x30, [sp], #160\n"
    "    ret\n"
    ".section .drectve\n"
    ".ascii \" -export:RibX64Enter\"\n"
    ".text\n");

static void run(void);

static void stop(const char *why, uint64_t at)
{
    char msg[300];
    const uint8_t *p = (const uint8_t *)at;
    w_snprintf(msg, sizeof msg, "This x64 program cannot go on: %s\n\nAt address %llx: %02X %02X %02X %02X %02X %02X",
               why, (unsigned long long)at, p[0], p[1], p[2], p[3], p[4], p[5]);
    SYS3(SYS_MSGBOX, "x64 program", msg, RIBOS_MB_ICONERROR);
    ExitProcess(0xC000001D);                /* STATUS_ILLEGAL_INSTRUCTION */
}

static void init(void)
{
    uint64_t t;
    __asm__ volatile("mov %0, x18" : "=r"(t));
    cpu_t **slot = (cpu_t **)(t + TEB_CPU);
    if (*slot && (*slot)->ready)
        return;
    if (!*slot) {
        *slot = VirtualAlloc(NULL, sizeof(cpu_t), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!*slot)
            stop("there is no memory for its registers", 0);
    }
    ribos_pe_start_t *st = RibGetStart();
    cpu.lo = st ? st->x64_base : 0;
    cpu.hi = st ? st->x64_end : 0;
    uint64_t teb;
    __asm__ volatile("mov %0, x18" : "=r"(teb));
    cpu.gs = teb;
    char *stack = VirtualAlloc(NULL, STACK_SIZE, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!stack)
        stop("there is no memory for its stack", 0);
    cpu.r[RSP] = (uint64_t)stack + STACK_SIZE - 512;
    /* the stack limits in the TEB, for code that checks them */
    ((uint64_t *)teb)[1] = (uint64_t)stack + STACK_SIZE;
    ((uint64_t *)teb)[2] = (uint64_t)stack;
    cpu.mxcsr = 0x1F80;
    cpu.flags = 0x202;
    cpu.ready = true;
}

/* ARM64 code called x64 code at target */
uint64_t x64_callback(uint64_t target, const uint64_t *xa, const double *da, const uint64_t *sa, double *dret)
{
    init();
    uint64_t saved_rip = cpu.rip, saved_rsp = cpu.r[RSP];
    uint64_t rsp = (cpu.r[RSP] - 0x80) & ~15ULL;
    uint64_t *args = (uint64_t *)(rsp + 0x20);
    for (int k = 0; k < 4; k++)
        args[k] = xa[4 + k];
    for (int k = 0; k < 4; k++)
        args[4 + k] = sa[k];
    rsp -= 8;
    *(uint64_t *)rsp = MAGIC_RET;
    cpu.r[RSP] = rsp;
    cpu.r[RCX] = xa[0];
    cpu.r[RDX] = xa[1];
    cpu.r[8] = xa[2];
    cpu.r[9] = xa[3];
    for (int k = 0; k < 4; k++) {
        cpu.x[k].df[0] = da[k];
        cpu.x[k].q[1] = 0;
    }
    cpu.rip = target;
    run();
    *dret = cpu.x[0].df[0];
    uint64_t result = cpu.r[RAX];
    cpu.r[RSP] = saved_rsp;
    cpu.rip = saved_rip;
    return result;
}

static bool is_native(uint64_t a) { return a < cpu.lo || a >= cpu.hi; }

/* x64 code called an ARM64 function; args_base: where argument 5 is */
static void call_native(uint64_t fn, uint64_t args_base)
{
    uint64_t xa[8], sa[8];
    double da[8], dret = 0;
    xa[0] = cpu.r[RCX];
    xa[1] = cpu.r[RDX];
    xa[2] = cpu.r[8];
    xa[3] = cpu.r[9];
    const uint64_t *more = (const uint64_t *)args_base;
    for (int k = 0; k < 4; k++)
        xa[4 + k] = more[k];
    for (int k = 0; k < 8; k++)
        sa[k] = more[4 + k];
    for (int k = 0; k < 4; k++)
        da[k] = cpu.x[k].df[0];
    for (int k = 4; k < 8; k++)             /* a mixed signature can push floats along */
        da[k] = *(const double *)&more[k - 4];
    cpu.r[RAX] = native_invoke(fn, xa, da, sa, &dret);
    cpu.x[0].df[0] = dret;
    cpu.x[0].q[1] = 0;
}

/* ---- decoding -------------------------------------------------------------------- */

static inline uint8_t fetch8(ins_t *in) { return *in->ip++; }
static inline uint16_t fetch16(ins_t *in) { uint16_t v; w_memcpy(&v, in->ip, 2); in->ip += 2; return v; }
static inline uint32_t fetch32(ins_t *in) { uint32_t v; w_memcpy(&v, in->ip, 4); in->ip += 4; return v; }
static inline uint64_t fetch64(ins_t *in) { uint64_t v; w_memcpy(&v, in->ip, 8); in->ip += 8; return v; }

static void modrm(ins_t *in)
{
    uint8_t m = fetch8(in);
    in->mod = m >> 6;
    in->reg = ((m >> 3) & 7) | ((in->rex & 4) << 1);
    in->rm = (m & 7) | ((in->rex & 1) << 3);
    in->has_ea = in->mod != 3;
    in->rip_rel = false;
    if (!in->has_ea)
        return;
    uint64_t ea = 0;
    int base = m & 7;
    if (base == 4) {                        /* SIB */
        uint8_t sib = fetch8(in);
        int scale = sib >> 6, index = ((sib >> 3) & 7) | ((in->rex & 2) << 2), b = (sib & 7) | ((in->rex & 1) << 3);
        if (index != 4)
            ea += cpu.r[index] << scale;
        if ((sib & 7) == 5 && in->mod == 0)
            ea += (int64_t)(int32_t)fetch32(in);
        else
            ea += cpu.r[b];
    } else if (base == 5 && in->mod == 0) {
        in->rip_rel = true;
        in->disp = (int32_t)fetch32(in);
    } else {
        ea += cpu.r[in->rm];
    }
    if (in->mod == 1)
        ea += (int64_t)(int8_t)fetch8(in);
    else if (in->mod == 2)
        ea += (int64_t)(int32_t)fetch32(in);
    in->ea = ea;
}

/* the operand's address, once all of the instruction has been read */
static inline uint64_t addr(ins_t *in)
{
    uint64_t a = in->rip_rel ? (uint64_t)in->ip + in->disp : in->ea;
    if (in->addr32)
        a &= 0xFFFFFFFF;
    if (in->seg == 0x65)
        a += cpu.gs;
    else if (in->seg == 0x64)
        a += cpu.fs;
    return a;
}

static inline uint64_t mask_of(int sz) { return sz == 8 ? ~0ULL : (1ULL << (sz * 8)) - 1; }
static inline uint64_t sign_of(int sz) { return 1ULL << (sz * 8 - 1); }

static uint64_t rd_mem(uint64_t a, int sz)
{
    switch (sz) {
    case 1: return *(uint8_t *)a;
    case 2: { uint16_t v; w_memcpy(&v, (void *)a, 2); return v; }
    case 4: { uint32_t v; w_memcpy(&v, (void *)a, 4); return v; }
    default: { uint64_t v; w_memcpy(&v, (void *)a, 8); return v; }
    }
}

static void wr_mem(uint64_t a, uint64_t v, int sz)
{
    switch (sz) {
    case 1: *(uint8_t *)a = (uint8_t)v; break;
    case 2: { uint16_t t = (uint16_t)v; w_memcpy((void *)a, &t, 2); break; }
    case 4: { uint32_t t = (uint32_t)v; w_memcpy((void *)a, &t, 4); break; }
    default: w_memcpy((void *)a, &v, 8); break;
    }
}

/* registers, with the byte registers' oddity: AH..BH without REX */
static uint64_t rd_reg(ins_t *in, int r, int sz)
{
    if (sz == 1) {
        if (!in->rex && r >= 4 && r < 8)
            return (cpu.r[r - 4] >> 8) & 0xFF;
        return cpu.r[r] & 0xFF;
    }
    return cpu.r[r] & mask_of(sz);
}

static void wr_reg(ins_t *in, int r, uint64_t v, int sz)
{
    switch (sz) {
    case 1:
        if (!in->rex && r >= 4 && r < 8)
            cpu.r[r - 4] = (cpu.r[r - 4] & ~0xFF00ULL) | ((v & 0xFF) << 8);
        else
            cpu.r[r] = (cpu.r[r] & ~0xFFULL) | (v & 0xFF);
        break;
    case 2: cpu.r[r] = (cpu.r[r] & ~0xFFFFULL) | (v & 0xFFFF); break;
    case 4: cpu.r[r] = v & 0xFFFFFFFF; break;           /* 32-bit writes clear the top */
    default: cpu.r[r] = v; break;
    }
}

static uint64_t rd_rm(ins_t *in, int sz) { return in->has_ea ? rd_mem(addr(in), sz) : rd_reg(in, in->rm, sz); }
static void wr_rm(ins_t *in, uint64_t v, int sz)
{
    if (in->has_ea)
        wr_mem(addr(in), v, sz);
    else
        wr_reg(in, in->rm, v, sz);
}

static int opsz(ins_t *in) { return (in->rex & 8) ? 8 : in->opsize ? 2 : 4; }

static uint64_t imm(ins_t *in, int sz)      /* immediates are at most 32 bits, sign-extended */
{
    switch (sz) {
    case 1: return (uint64_t)(int64_t)(int8_t)fetch8(in);
    case 2: return (uint64_t)(int64_t)(int16_t)fetch16(in);
    default: return (uint64_t)(int64_t)(int32_t)fetch32(in);
    }
}

static void push(uint64_t v)
{
    cpu.r[RSP] -= 8;
    *(uint64_t *)cpu.r[RSP] = v;
}

static uint64_t pop(void)
{
    uint64_t v = *(uint64_t *)cpu.r[RSP];
    cpu.r[RSP] += 8;
    return v;
}

/* ---- flags ---------------------------------------------------------------------- */

static inline bool parity(uint64_t v) { return !(__builtin_popcount((unsigned)(v & 0xFF)) & 1); }

static void set_szp(uint64_t r, int sz)
{
    r &= mask_of(sz);
    cpu.flags &= ~(ZF | SF | PF);
    if (!r) cpu.flags |= ZF;
    if (r & sign_of(sz)) cpu.flags |= SF;
    if (parity(r)) cpu.flags |= PF;
}

static uint64_t alu(int op, uint64_t a, uint64_t b, int sz)
{
    uint64_t m = mask_of(sz), sb = sign_of(sz), r = 0;
    a &= m;
    b &= m;
    uint64_t carry_in = cpu.flags & CF ? 1 : 0;
    switch (op) {
    case 0: case 2: {                       /* add, adc */
        uint64_t c = op == 2 ? carry_in : 0;
        r = (a + b + c) & m;
        cpu.flags &= ~(CF | OF | AF);
        if (r < a || (c && r == a)) cpu.flags |= CF;
        if (~(a ^ b) & (a ^ r) & sb) cpu.flags |= OF;
        if ((a ^ b ^ r) & 0x10) cpu.flags |= AF;
        break;
    }
    case 3: case 5: case 7: {               /* sbb, sub, cmp */
        uint64_t c = op == 3 ? carry_in : 0;
        r = (a - b - c) & m;
        cpu.flags &= ~(CF | OF | AF);
        if (a < b || (c && a == b)) cpu.flags |= CF;
        if ((a ^ b) & (a ^ r) & sb) cpu.flags |= OF;
        if ((a ^ b ^ r) & 0x10) cpu.flags |= AF;
        break;
    }
    case 1: r = a | b; cpu.flags &= ~(CF | OF); break;
    case 4: r = a & b; cpu.flags &= ~(CF | OF); break;
    case 6: r = a ^ b; cpu.flags &= ~(CF | OF); break;
    }
    set_szp(r, sz);
    return r;
}

static bool cond(int cc)
{
    uint64_t f = cpu.flags;
    bool r;
    switch (cc >> 1) {
    case 0: r = f & OF; break;
    case 1: r = f & CF; break;
    case 2: r = f & ZF; break;
    case 3: r = (f & CF) || (f & ZF); break;
    case 4: r = f & SF; break;
    case 5: r = f & PF; break;
    case 6: r = !(f & SF) != !(f & OF); break;
    default: r = (f & ZF) || (!(f & SF) != !(f & OF)); break;
    }
    return (cc & 1) ? !r : r;
}

static uint64_t shift(int op, uint64_t v, unsigned count, int sz)
{
    int bits = sz * 8;
    uint64_t m = mask_of(sz), sb = sign_of(sz);
    count &= sz == 8 ? 63 : 31;
    v &= m;
    if (!count)
        return v;
    uint64_t r = v;
    switch (op) {
    case 0:                                 /* rol */
        count %= bits;
        r = ((v << count) | (v >> ((bits - count) % bits))) & m;
        cpu.flags = (cpu.flags & ~CF) | (r & 1 ? CF : 0);
        cpu.flags = (cpu.flags & ~OF) | ((!!(r & sb) ^ !!(r & 1)) ? OF : 0);
        return r;
    case 1:                                 /* ror */
        count %= bits;
        r = ((v >> count) | (v << ((bits - count) % bits))) & m;
        cpu.flags = (cpu.flags & ~CF) | (r & sb ? CF : 0);
        cpu.flags = (cpu.flags & ~OF) | ((!!(r & sb) ^ !!(r & (sb >> 1))) ? OF : 0);
        return r;
    case 2: case 3: {                       /* rcl, rcr: one bit at a time */
        for (unsigned i = 0; i < count; i++) {
            uint64_t c = cpu.flags & CF ? 1 : 0;
            if (op == 2) {
                cpu.flags = (cpu.flags & ~CF) | (r & sb ? CF : 0);
                r = ((r << 1) | c) & m;
            } else {
                cpu.flags = (cpu.flags & ~CF) | (r & 1 ? CF : 0);
                r = (r >> 1) | (c ? sb : 0);
            }
        }
        return r;
    }
    case 4: case 6:                         /* shl */
        r = (v << count) & m;
        cpu.flags = (cpu.flags & ~CF) | ((count <= (unsigned)bits && (v >> (bits - count)) & 1) ? CF : 0);
        cpu.flags = (cpu.flags & ~OF) | ((!!(r & sb) ^ !!(cpu.flags & CF)) ? OF : 0);
        break;
    case 5:                                 /* shr */
        r = v >> count;
        cpu.flags = (cpu.flags & ~CF) | ((v >> (count - 1)) & 1 ? CF : 0);
        cpu.flags = (cpu.flags & ~OF) | (v & sb ? OF : 0);
        break;
    case 7: {                               /* sar */
        int64_t s = (int64_t)(v << (64 - bits)) >> (64 - bits);
        r = (uint64_t)(s >> count) & m;
        cpu.flags = (cpu.flags & ~CF) | ((s >> (count - 1)) & 1 ? CF : 0);
        cpu.flags &= ~OF;
        break;
    }
    }
    set_szp(r, sz);
    return r;
}

/* 128 by 64 division, for div and idiv with something in rdx */
static bool udiv128(uint64_t hi, uint64_t lo, uint64_t d, uint64_t *q, uint64_t *r)
{
    if (!d || hi >= d)
        return false;
    if (!hi) {
        *q = lo / d;
        *r = lo % d;
        return true;
    }
    uint64_t quo = 0, rem = hi;
    for (int i = 63; i >= 0; i--) {
        bool top = rem >> 63;
        rem = (rem << 1) | ((lo >> i) & 1);
        if (top || rem >= d) {
            rem -= d;
            quo |= 1ULL << i;
        }
    }
    *q = quo;
    *r = rem;
    return true;
}

/* ---- SSE ----------------------------------------------------------------------- */

static void rd_xmm_rm(ins_t *in, xmm_t *out, int bytes)
{
    if (!in->has_ea) {
        *out = cpu.x[in->rm];
        return;
    }
    w_memset(out, 0, sizeof *out);
    w_memcpy(out, (void *)addr(in), bytes);
}

static double round_mode(double v, int mode)
{
    switch (mode & 3) {
    case 0: return __builtin_rint(v);
    case 1: return __builtin_floor(v);
    case 2: return __builtin_ceil(v);
    default: return __builtin_trunc(v);
    }
}

static int64_t cvt_si(double v, bool truncate, int sz)
{
    double r = truncate ? __builtin_trunc(v) : round_mode(v, (cpu.mxcsr >> 13) & 3);
    double lim = sz == 8 ? 9.2233720368547758e18 : 2147483648.0;
    if (r != r || r >= lim || r < -lim)
        return sz == 8 ? (int64_t)0x8000000000000000ULL : (int32_t)0x80000000;
    return (int64_t)r;
}

static void comis(double a, double b)
{
    cpu.flags &= ~(ZF | PF | CF | OF | SF | AF);
    if (a != a || b != b)
        cpu.flags |= ZF | PF | CF;
    else if (a < b)
        cpu.flags |= CF;
    else if (a == b)
        cpu.flags |= ZF;
}

static bool cmp_pred(double a, double b, int p)
{
    bool un = a != a || b != b;
    switch (p & 7) {
    case 0: return !un && a == b;
    case 1: return !un && a < b;
    case 2: return !un && a <= b;
    case 3: return un;
    case 4: return un || a != b;
    case 5: return un || !(a < b);
    case 6: return un || !(a <= b);
    default: return !un;
    }
}

static inline uint8_t sat_u8(int v) { return v < 0 ? 0 : v > 255 ? 255 : (uint8_t)v; }
static inline int8_t sat_s8(int v) { return v < -128 ? -128 : v > 127 ? 127 : (int8_t)v; }
static inline int16_t sat_s16(int v) { return v < -32768 ? -32768 : v > 32767 ? 32767 : (int16_t)v; }
static inline uint16_t sat_u16(int v) { return v < 0 ? 0 : v > 65535 ? 65535 : (uint16_t)v; }

static void sse(ins_t *in, uint8_t op)
{
    int p = in->opsize ? 0x66 : in->rep;    /* the mandatory prefix */
    xmm_t s, *d;
    switch (op) {
    case 0x10: case 0x11: {                 /* movups/movupd/movss/movsd */
        modrm(in);
        int bytes = p == 0xF3 ? 4 : p == 0xF2 ? 8 : 16;
        if (op == 0x10) {
            d = &cpu.x[in->reg];
            if (in->has_ea) {
                rd_xmm_rm(in, &s, bytes);
                *d = s;                     /* a load clears the rest */
            } else {
                w_memcpy(d, &cpu.x[in->rm], bytes);
            }
        } else if (in->has_ea) {
            w_memcpy((void *)addr(in), &cpu.x[in->reg], bytes);
        } else {
            w_memcpy(&cpu.x[in->rm], &cpu.x[in->reg], bytes);
        }
        return;
    }
    case 0x12: case 0x13: case 0x16: case 0x17: {   /* the low or high halves */
        modrm(in);
        bool high = op >= 0x16, store = op & 1;
        if (p == 0xF2 && op == 0x12) {      /* movddup */
            rd_xmm_rm(in, &s, 8);
            cpu.x[in->reg].q[0] = cpu.x[in->reg].q[1] = s.q[0];
            return;
        }
        if (store) {
            wr_mem(addr(in), cpu.x[in->reg].q[high], 8);
        } else if (in->has_ea) {
            cpu.x[in->reg].q[high] = rd_mem(addr(in), 8);
        } else if (op == 0x12) {            /* movhlps */
            cpu.x[in->reg].q[0] = cpu.x[in->rm].q[1];
        } else {                            /* movlhps */
            cpu.x[in->reg].q[1] = cpu.x[in->rm].q[0];
        }
        return;
    }
    case 0x14: case 0x15: {                 /* unpcklps/pd, unpckhps/pd */
        modrm(in);
        rd_xmm_rm(in, &s, 16);
        d = &cpu.x[in->reg];
        xmm_t a = *d, r;
        int h = op == 0x15;
        if (p == 0x66) {
            r.q[0] = a.q[h];
            r.q[1] = s.q[h];
        } else {
            r.d[0] = a.d[2 * h];
            r.d[1] = s.d[2 * h];
            r.d[2] = a.d[2 * h + 1];
            r.d[3] = s.d[2 * h + 1];
        }
        *d = r;
        return;
    }
    case 0x28: case 0x29:                   /* movaps/movapd */
        modrm(in);
        if (op == 0x28) {
            rd_xmm_rm(in, &s, 16);
            cpu.x[in->reg] = s;
        } else if (in->has_ea) {
            w_memcpy((void *)addr(in), &cpu.x[in->reg], 16);
        } else {
            cpu.x[in->rm] = cpu.x[in->reg];
        }
        return;
    case 0x2A: {                            /* cvtsi2ss/sd */
        modrm(in);
        int sz = (in->rex & 8) ? 8 : 4;
        int64_t v = sz == 8 ? (int64_t)rd_rm(in, 8) : (int32_t)rd_rm(in, 4);
        if (p == 0xF3)
            cpu.x[in->reg].f[0] = (float)v;
        else
            cpu.x[in->reg].df[0] = (double)v;
        return;
    }
    case 0x2B: case 0xE7:                   /* movntps / movntdq */
        modrm(in);
        w_memcpy((void *)addr(in), &cpu.x[in->reg], 16);
        return;
    case 0x2C: case 0x2D: {                 /* cvt(t)ss/sd2si */
        modrm(in);
        int sz = (in->rex & 8) ? 8 : 4;
        rd_xmm_rm(in, &s, 8);
        double v = p == 0xF3 ? (double)s.f[0] : s.df[0];
        wr_reg(in, in->reg, (uint64_t)cvt_si(v, op == 0x2C, sz), sz);
        return;
    }
    case 0x2E: case 0x2F:                   /* (u)comiss/sd */
        modrm(in);
        rd_xmm_rm(in, &s, 8);
        if (p == 0x66)
            comis(cpu.x[in->reg].df[0], s.df[0]);
        else
            comis(cpu.x[in->reg].f[0], s.f[0]);
        return;
    case 0x50: {                            /* movmskps/pd */
        modrm(in);
        xmm_t *x = &cpu.x[in->rm];
        uint64_t m = p == 0x66 ? (x->q[0] >> 63) | ((x->q[1] >> 63) << 1)
                               : (x->d[0] >> 31) | ((x->d[1] >> 31) << 1) | ((x->d[2] >> 31) << 2) | ((x->d[3] >> 31) << 3);
        wr_reg(in, in->reg, m, 4);
        return;
    }
    case 0x51: case 0x58: case 0x59: case 0x5C: case 0x5D: case 0x5E: case 0x5F: {
        modrm(in);
        bool scalar = p == 0xF3 || p == 0xF2, dbl = p == 0x66 || p == 0xF2;
        rd_xmm_rm(in, &s, scalar ? (dbl ? 8 : 4) : 16);
        d = &cpu.x[in->reg];
        int n = scalar ? 1 : dbl ? 2 : 4;
        for (int i = 0; i < n; i++) {
            if (dbl) {
                double a = d->df[i], b = s.df[i], r;
                switch (op) {
                case 0x51: r = __builtin_sqrt(b); break;
                case 0x58: r = a + b; break;
                case 0x59: r = a * b; break;
                case 0x5C: r = a - b; break;
                case 0x5D: r = a < b ? a : b; break;
                case 0x5E: r = a / b; break;
                default: r = a > b ? a : b; break;
                }
                d->df[i] = r;
            } else {
                float a = d->f[i], b = s.f[i], r;
                switch (op) {
                case 0x51: r = __builtin_sqrtf(b); break;
                case 0x58: r = a + b; break;
                case 0x59: r = a * b; break;
                case 0x5C: r = a - b; break;
                case 0x5D: r = a < b ? a : b; break;
                case 0x5E: r = a / b; break;
                default: r = a > b ? a : b; break;
                }
                d->f[i] = r;
            }
        }
        return;
    }
    case 0x54: case 0x55: case 0x56: case 0x57:     /* and, andn, or, xor (ps/pd) */
    case 0xDB: case 0xDF: case 0xEB: case 0xEF:     /* pand, pandn, por, pxor */
        modrm(in);
        rd_xmm_rm(in, &s, 16);
        d = &cpu.x[in->reg];
        for (int i = 0; i < 2; i++) {
            if (op == 0x54 || op == 0xDB) d->q[i] &= s.q[i];
            else if (op == 0x55 || op == 0xDF) d->q[i] = ~d->q[i] & s.q[i];
            else if (op == 0x56 || op == 0xEB) d->q[i] |= s.q[i];
            else d->q[i] ^= s.q[i];
        }
        return;
    case 0x5A: {                            /* conversions between float and double */
        modrm(in);
        d = &cpu.x[in->reg];
        if (p == 0xF3) {
            rd_xmm_rm(in, &s, 4);
            d->df[0] = s.f[0];
        } else if (p == 0xF2) {
            rd_xmm_rm(in, &s, 8);
            d->f[0] = (float)s.df[0];
        } else if (p == 0x66) {
            rd_xmm_rm(in, &s, 16);
            d->f[0] = (float)s.df[0];
            d->f[1] = (float)s.df[1];
            d->q[1] = 0;
        } else {
            rd_xmm_rm(in, &s, 8);
            double a = s.f[0], b = s.f[1];
            d->df[0] = a;
            d->df[1] = b;
        }
        return;
    }
    case 0x5B: {                            /* cvtdq2ps, cvtps2dq, cvttps2dq */
        modrm(in);
        rd_xmm_rm(in, &s, 16);
        d = &cpu.x[in->reg];
        for (int i = 0; i < 4; i++)
            if (p == 0)
                d->f[i] = (float)s.sd[i];
            else
                d->sd[i] = (int32_t)cvt_si(s.f[i], p == 0xF3, 4);
        return;
    }
    case 0xE6: {                            /* cvttpd2dq (66), cvtdq2pd (F3), cvtpd2dq (F2) */
        modrm(in);
        rd_xmm_rm(in, &s, 16);
        d = &cpu.x[in->reg];
        if (p == 0xF3) {
            double a = s.sd[0], b = s.sd[1];
            d->df[0] = a;
            d->df[1] = b;
        } else {
            d->sd[0] = (int32_t)cvt_si(s.df[0], p == 0x66, 4);
            d->sd[1] = (int32_t)cvt_si(s.df[1], p == 0x66, 4);
            d->q[1] = 0;
        }
        return;
    }
    case 0x6E: {                            /* movd/movq xmm, r/m */
        modrm(in);
        int sz = (in->rex & 8) ? 8 : 4;
        uint64_t v = rd_rm(in, sz);
        w_memset(&cpu.x[in->reg], 0, 16);
        cpu.x[in->reg].q[0] = v;
        return;
    }
    case 0x7E:
        modrm(in);
        if (p == 0xF3) {                    /* movq xmm, xmm/m64 */
            rd_xmm_rm(in, &s, 8);
            cpu.x[in->reg].q[0] = s.q[0];
            cpu.x[in->reg].q[1] = 0;
        } else {                            /* movd/movq r/m, xmm */
            int sz = (in->rex & 8) ? 8 : 4;
            wr_rm(in, cpu.x[in->reg].q[0] & mask_of(sz), sz);
        }
        return;
    case 0x6F: case 0x7F:                   /* movdqa/movdqu */
        modrm(in);
        if (op == 0x6F) {
            rd_xmm_rm(in, &s, 16);
            cpu.x[in->reg] = s;
        } else if (in->has_ea) {
            w_memcpy((void *)addr(in), &cpu.x[in->reg], 16);
        } else {
            cpu.x[in->rm] = cpu.x[in->reg];
        }
        return;
    case 0xD6:                              /* movq xmm/m64, xmm */
        modrm(in);
        if (in->has_ea)
            wr_mem(addr(in), cpu.x[in->reg].q[0], 8);
        else {
            cpu.x[in->rm].q[0] = cpu.x[in->reg].q[0];
            cpu.x[in->rm].q[1] = 0;
        }
        return;
    case 0x70: {                            /* pshufd / pshufhw / pshuflw */
        modrm(in);
        uint8_t o = fetch8(in);
        rd_xmm_rm(in, &s, 16);
        xmm_t r = s;
        if (p == 0x66)
            for (int i = 0; i < 4; i++)
                r.d[i] = s.d[(o >> (2 * i)) & 3];
        else if (p == 0xF3)
            for (int i = 0; i < 4; i++)
                r.w[4 + i] = s.w[4 + ((o >> (2 * i)) & 3)];
        else
            for (int i = 0; i < 4; i++)
                r.w[i] = s.w[(o >> (2 * i)) & 3];
        cpu.x[in->reg] = r;
        return;
    }
    case 0x71: case 0x72: case 0x73: {     /* shifts by an immediate */
        modrm(in);
        uint8_t n = fetch8(in);
        xmm_t *x = &cpu.x[in->rm];
        int kind = in->reg & 7;
        if (op == 0x73 && (kind == 3 || kind == 7)) {       /* byte shifts of the whole register */
            xmm_t r;
            w_memset(&r, 0, 16);
            for (int i = 0; i < 16; i++) {
                int from = kind == 3 ? i + n : i - n;
                if (from >= 0 && from < 16)
                    r.b[i] = x->b[from];
            }
            *x = r;
            return;
        }
        int lanes = op == 0x71 ? 8 : op == 0x72 ? 4 : 2, bits = 128 / lanes;
        for (int i = 0; i < lanes; i++) {
            uint64_t v = lanes == 8 ? x->w[i] : lanes == 4 ? x->d[i] : x->q[i];
            int64_t sv = lanes == 8 ? x->sw[i] : lanes == 4 ? x->sd[i] : x->sq[i];
            uint64_t r;
            if (kind == 2) r = n >= bits ? 0 : v >> n;
            else if (kind == 6) r = n >= bits ? 0 : v << n;
            else if (kind == 4) r = (uint64_t)(sv >> (n >= bits ? bits - 1 : n));
            else stop("an unknown SSE shift", in->start);
            if (lanes == 8) x->w[i] = (uint16_t)r;
            else if (lanes == 4) x->d[i] = (uint32_t)r;
            else x->q[i] = r;
        }
        return;
    }
    case 0xD1: case 0xD2: case 0xD3: case 0xE1: case 0xE2: case 0xF1: case 0xF2: case 0xF3: {  /* shifts by xmm */
        modrm(in);
        rd_xmm_rm(in, &s, 16);
        uint64_t n = s.q[0];
        xmm_t *x = &cpu.x[in->reg];
        int lanes = (op & 3) == 1 ? 8 : (op & 3) == 2 ? 4 : 2, bits = 128 / lanes;
        for (int i = 0; i < lanes; i++) {
            uint64_t v = lanes == 8 ? x->w[i] : lanes == 4 ? x->d[i] : x->q[i];
            int64_t sv = lanes == 8 ? x->sw[i] : lanes == 4 ? x->sd[i] : x->sq[i];
            uint64_t r = op >= 0xF1 ? (n >= (uint64_t)bits ? 0 : v << n) : op >= 0xE1 ? (uint64_t)(sv >> (n >= (uint64_t)bits ? bits - 1 : n))
                                                                                     : (n >= (uint64_t)bits ? 0 : v >> n);
            if (lanes == 8) x->w[i] = (uint16_t)r;
            else if (lanes == 4) x->d[i] = (uint32_t)r;
            else x->q[i] = r;
        }
        return;
    }
    case 0xC2: {                            /* cmpps/pd/ss/sd */
        modrm(in);
        bool scalar = p == 0xF3 || p == 0xF2, dbl = p == 0x66 || p == 0xF2;
        rd_xmm_rm(in, &s, scalar ? (dbl ? 8 : 4) : 16);
        int pred = fetch8(in);
        d = &cpu.x[in->reg];
        int n = scalar ? 1 : dbl ? 2 : 4;
        for (int i = 0; i < n; i++)
            if (dbl)
                d->q[i] = cmp_pred(d->df[i], s.df[i], pred) ? ~0ULL : 0;
            else
                d->d[i] = cmp_pred(d->f[i], s.f[i], pred) ? ~0u : 0;
        return;
    }
    case 0xC6: {                            /* shufps/pd */
        modrm(in);
        rd_xmm_rm(in, &s, 16);
        uint8_t o = fetch8(in);
        d = &cpu.x[in->reg];
        xmm_t a = *d, r;
        if (p == 0x66) {
            r.q[0] = a.q[o & 1];
            r.q[1] = s.q[(o >> 1) & 1];
        } else {
            r.d[0] = a.d[o & 3];
            r.d[1] = a.d[(o >> 2) & 3];
            r.d[2] = s.d[(o >> 4) & 3];
            r.d[3] = s.d[(o >> 6) & 3];
        }
        *d = r;
        return;
    }
    case 0xC4: case 0xC5: {                 /* pinsrw, pextrw */
        modrm(in);
        if (op == 0xC4) {
            uint64_t v = rd_rm(in, 2);
            uint8_t i = fetch8(in);
            cpu.x[in->reg].w[i & 7] = (uint16_t)v;
        } else {
            uint8_t i = fetch8(in);
            wr_reg(in, in->reg, cpu.x[in->rm].w[i & 7], 4);
        }
        return;
    }
    case 0xD7: {                            /* pmovmskb */
        modrm(in);
        uint32_t m = 0;
        for (int i = 0; i < 16; i++)
            m |= (uint32_t)(cpu.x[in->rm].b[i] >> 7) << i;
        wr_reg(in, in->reg, m, 4);
        return;
    }
    }
    /* integer SIMD on all lanes: the 66-prefixed ones */
    if (p != 0x66)
        stop("an SSE instruction RibOS does not have", in->start);
    modrm(in);
    rd_xmm_rm(in, &s, 16);
    d = &cpu.x[in->reg];
    xmm_t a = *d, r = a;
    switch (op) {
    case 0x60: case 0x61: case 0x62: case 0x6C:     /* punpckl */
    case 0x68: case 0x69: case 0x6A: case 0x6D: {   /* punpckh */
        int size = (op & 0xF) == 0xC || (op & 0xF) == 0xD ? 8 : 1 << (op & 3);
        int half = op >= 0x68 ? 8 : 0, n = 8 / size;
        for (int i = 0; i < n; i++) {
            w_memcpy(r.b + 2 * i * size, a.b + half + i * size, size);
            w_memcpy(r.b + (2 * i + 1) * size, s.b + half + i * size, size);
        }
        break;
    }
    case 0x63: for (int i = 0; i < 8; i++) { r.sb[i] = sat_s8(a.sw[i]); r.sb[8 + i] = sat_s8(s.sw[i]); } break;
    case 0x67: for (int i = 0; i < 8; i++) { r.b[i] = sat_u8(a.sw[i]); r.b[8 + i] = sat_u8(s.sw[i]); } break;
    case 0x6B: for (int i = 0; i < 4; i++) { r.sw[i] = sat_s16(a.sd[i]); r.sw[4 + i] = sat_s16(s.sd[i]); } break;
    case 0x64: for (int i = 0; i < 16; i++) r.b[i] = a.sb[i] > s.sb[i] ? 0xFF : 0; break;
    case 0x65: for (int i = 0; i < 8; i++) r.w[i] = a.sw[i] > s.sw[i] ? 0xFFFF : 0; break;
    case 0x66: for (int i = 0; i < 4; i++) r.d[i] = a.sd[i] > s.sd[i] ? ~0u : 0; break;
    case 0x74: for (int i = 0; i < 16; i++) r.b[i] = a.b[i] == s.b[i] ? 0xFF : 0; break;
    case 0x75: for (int i = 0; i < 8; i++) r.w[i] = a.w[i] == s.w[i] ? 0xFFFF : 0; break;
    case 0x76: for (int i = 0; i < 4; i++) r.d[i] = a.d[i] == s.d[i] ? ~0u : 0; break;
    case 0xD4: for (int i = 0; i < 2; i++) r.q[i] = a.q[i] + s.q[i]; break;
    case 0xD5: for (int i = 0; i < 8; i++) r.w[i] = (uint16_t)(a.sw[i] * s.sw[i]); break;
    case 0xD8: for (int i = 0; i < 16; i++) r.b[i] = sat_u8(a.b[i] - s.b[i]); break;
    case 0xD9: for (int i = 0; i < 8; i++) r.w[i] = sat_u16(a.w[i] - s.w[i]); break;
    case 0xDA: for (int i = 0; i < 16; i++) r.b[i] = a.b[i] < s.b[i] ? a.b[i] : s.b[i]; break;
    case 0xDC: for (int i = 0; i < 16; i++) r.b[i] = sat_u8(a.b[i] + s.b[i]); break;
    case 0xDD: for (int i = 0; i < 8; i++) r.w[i] = sat_u16(a.w[i] + s.w[i]); break;
    case 0xDE: for (int i = 0; i < 16; i++) r.b[i] = a.b[i] > s.b[i] ? a.b[i] : s.b[i]; break;
    case 0xE0: for (int i = 0; i < 16; i++) r.b[i] = (uint8_t)((a.b[i] + s.b[i] + 1) >> 1); break;
    case 0xE3: for (int i = 0; i < 8; i++) r.w[i] = (uint16_t)((a.w[i] + s.w[i] + 1) >> 1); break;
    case 0xE4: for (int i = 0; i < 8; i++) r.w[i] = (uint16_t)((a.w[i] * s.w[i]) >> 16); break;
    case 0xE5: for (int i = 0; i < 8; i++) r.w[i] = (uint16_t)((a.sw[i] * s.sw[i]) >> 16); break;
    case 0xE8: for (int i = 0; i < 16; i++) r.sb[i] = sat_s8(a.sb[i] - s.sb[i]); break;
    case 0xE9: for (int i = 0; i < 8; i++) r.sw[i] = sat_s16(a.sw[i] - s.sw[i]); break;
    case 0xEA: for (int i = 0; i < 8; i++) r.sw[i] = a.sw[i] < s.sw[i] ? a.sw[i] : s.sw[i]; break;
    case 0xEC: for (int i = 0; i < 16; i++) r.sb[i] = sat_s8(a.sb[i] + s.sb[i]); break;
    case 0xED: for (int i = 0; i < 8; i++) r.sw[i] = sat_s16(a.sw[i] + s.sw[i]); break;
    case 0xEE: for (int i = 0; i < 8; i++) r.sw[i] = a.sw[i] > s.sw[i] ? a.sw[i] : s.sw[i]; break;
    case 0xF4: r.q[0] = (uint64_t)a.d[0] * s.d[0]; r.q[1] = (uint64_t)a.d[2] * s.d[2]; break;
    case 0xF5: for (int i = 0; i < 4; i++) r.sd[i] = a.sw[2 * i] * s.sw[2 * i] + a.sw[2 * i + 1] * s.sw[2 * i + 1]; break;
    case 0xF6: {
        uint32_t s0 = 0, s1 = 0;
        for (int i = 0; i < 8; i++) {
            s0 += a.b[i] > s.b[i] ? a.b[i] - s.b[i] : s.b[i] - a.b[i];
            s1 += a.b[8 + i] > s.b[8 + i] ? a.b[8 + i] - s.b[8 + i] : s.b[8 + i] - a.b[8 + i];
        }
        r.q[0] = s0;
        r.q[1] = s1;
        break;
    }
    case 0xF8: for (int i = 0; i < 16; i++) r.b[i] = a.b[i] - s.b[i]; break;
    case 0xF9: for (int i = 0; i < 8; i++) r.w[i] = a.w[i] - s.w[i]; break;
    case 0xFA: for (int i = 0; i < 4; i++) r.d[i] = a.d[i] - s.d[i]; break;
    case 0xFB: for (int i = 0; i < 2; i++) r.q[i] = a.q[i] - s.q[i]; break;
    case 0xFC: for (int i = 0; i < 16; i++) r.b[i] = a.b[i] + s.b[i]; break;
    case 0xFD: for (int i = 0; i < 8; i++) r.w[i] = a.w[i] + s.w[i]; break;
    case 0xFE: for (int i = 0; i < 4; i++) r.d[i] = a.d[i] + s.d[i]; break;
    default: stop("an SSE2 instruction RibOS does not have", in->start);
    }
    *d = r;
}

/* ---- one instruction --------------------------------------------------------------- */

static void string_op(ins_t *in, uint8_t op)
{
    int sz = (op & 1) ? opsz(in) : 1;
    int64_t step = (cpu.flags & DF) ? -sz : sz;
    bool rep = in->rep != 0;
    uint64_t count = rep ? cpu.r[RCX] : 1;
    if (in->addr32 && rep)
        count &= 0xFFFFFFFF;
    /* the common cases at full speed */
    if (rep && step > 0 && (op == 0xA4 || op == 0xA5)) {
        w_memcpy((void *)cpu.r[RDI], (void *)cpu.r[RSI], count * sz);
        cpu.r[RDI] += count * sz;
        cpu.r[RSI] += count * sz;
        cpu.r[RCX] = 0;
        return;
    }
    if (rep && step > 0 && sz == 1 && op == 0xAA) {
        w_memset((void *)cpu.r[RDI], (int)cpu.r[RAX], count);
        cpu.r[RDI] += count;
        cpu.r[RCX] = 0;
        return;
    }
    while (count) {
        switch (op) {
        case 0xA4: case 0xA5:
            wr_mem(cpu.r[RDI], rd_mem(cpu.r[RSI], sz), sz);
            cpu.r[RSI] += step;
            cpu.r[RDI] += step;
            break;
        case 0xAA: case 0xAB:
            wr_mem(cpu.r[RDI], cpu.r[RAX], sz);
            cpu.r[RDI] += step;
            break;
        case 0xAC: case 0xAD:
            wr_reg(in, RAX, rd_mem(cpu.r[RSI], sz), sz);
            cpu.r[RSI] += step;
            break;
        case 0xA6: case 0xA7:
            alu(7, rd_mem(cpu.r[RSI], sz), rd_mem(cpu.r[RDI], sz), sz);
            cpu.r[RSI] += step;
            cpu.r[RDI] += step;
            break;
        case 0xAE: case 0xAF:
            alu(7, cpu.r[RAX], rd_mem(cpu.r[RDI], sz), sz);
            cpu.r[RDI] += step;
            break;
        }
        count--;
        if (rep)
            cpu.r[RCX] = count;
        if (rep && (op == 0xA6 || op == 0xA7 || op == 0xAE || op == 0xAF)) {
            bool zf = cpu.flags & ZF;
            if ((in->rep == 0xF3 && !zf) || (in->rep == 0xF2 && zf))
                break;
        }
    }
}

static void cpuid(void)
{
    uint32_t leaf = (uint32_t)cpu.r[RAX];
    uint32_t a = 0, b = 0, c = 0, d = 0;
    if (leaf == 0) {
        a = 1;
        w_memcpy(&b, "Genu", 4);
        w_memcpy(&d, "ineI", 4);
        w_memcpy(&c, "ntel", 4);
    } else if (leaf == 1) {
        a = 0x000306A9;                     /* a modest x64 processor */
        d = (1 << 0) | (1 << 4) | (1 << 8) | (1 << 15) | (1 << 19) | (1 << 23) | (1 << 24) | (1 << 25) | (1 << 26);
        c = 0;
    } else if (leaf == 0x80000000) {
        a = 0x80000004;
    } else if (leaf >= 0x80000002 && leaf <= 0x80000004) {
        static const char brand[48] = "RibOS x64 emulator on ARM64";
        const uint32_t *p = (const uint32_t *)(brand + (leaf - 0x80000002) * 16);
        a = p[0], b = p[1], c = p[2], d = p[3];
    }
    cpu.r[RAX] = a;
    cpu.r[RBX] = b;
    cpu.r[RCX] = c;
    cpu.r[RDX] = d;
}

static void step(void)
{
    ins_t in;
    w_memset(&in, 0, sizeof in);
    in.start = cpu.rip;
    in.ip = (const uint8_t *)cpu.rip;
    uint8_t op;
    for (;;) {                              /* prefixes */
        op = fetch8(&in);
        if (op == 0x66) in.opsize = 1;
        else if (op == 0x67) in.addr32 = 1;
        else if (op == 0xF2 || op == 0xF3) in.rep = op;
        else if (op == 0xF0) in.lock = 1;
        else if (op == 0x64 || op == 0x65) in.seg = op;
        else if (op == 0x2E || op == 0x3E || op == 0x26 || op == 0x36) ;
        else break;
    }
    if ((op & 0xF0) == 0x40) {
        in.rex = op;
        op = fetch8(&in);
    }
    int sz = opsz(&in);
#define NEXT() (cpu.rip = (uint64_t)in.ip)
    if (op < 0x40 && (op & 7) < 6) {        /* the eight ALU operations, six forms each */
        int kind = op >> 3, form = op & 7;
        uint64_t a, b, r;
        switch (form) {
        case 0: case 1: {                   /* r/m, reg */
            int s = form == 0 ? 1 : sz;
            modrm(&in);
            a = rd_rm(&in, s);
            b = rd_reg(&in, in.reg, s);
            r = alu(kind, a, b, s);
            if (kind != 7)
                wr_rm(&in, r, s);
            break;
        }
        case 2: case 3: {                   /* reg, r/m */
            int s = form == 2 ? 1 : sz;
            modrm(&in);
            a = rd_reg(&in, in.reg, s);
            b = rd_rm(&in, s);
            r = alu(kind, a, b, s);
            if (kind != 7)
                wr_reg(&in, in.reg, r, s);
            break;
        }
        default: {                          /* al/eax, immediate */
            int s = form == 4 ? 1 : sz;
            b = imm(&in, s == 8 ? 4 : s);
            r = alu(kind, cpu.r[RAX], b, s);
            if (kind != 7)
                wr_reg(&in, RAX, r, s);
            break;
        }
        }
        NEXT();
        return;
    }
    switch (op) {
    case 0x50: case 0x51: case 0x52: case 0x53: case 0x54: case 0x55: case 0x56: case 0x57: {
        uint64_t v = cpu.r[(op & 7) | ((in.rex & 1) << 3)];
        NEXT();
        push(v);
        return;
    }
    case 0x58: case 0x59: case 0x5A: case 0x5B: case 0x5C: case 0x5D: case 0x5E: case 0x5F: {
        NEXT();
        uint64_t v = pop();
        cpu.r[(op & 7) | ((in.rex & 1) << 3)] = v;
        return;
    }
    case 0x63:                              /* movsxd */
        modrm(&in);
        wr_reg(&in, in.reg, (uint64_t)(int64_t)(int32_t)rd_rm(&in, 4), sz);
        NEXT();
        return;
    case 0x68: case 0x6A: {
        uint64_t v = imm(&in, op == 0x6A ? 1 : 4);
        NEXT();
        push(v);
        return;
    }
    case 0x69: case 0x6B: {                 /* imul r, r/m, imm */
        modrm(&in);
        int64_t b = (int64_t)imm(&in, op == 0x6B ? 1 : (sz == 2 ? 2 : 4));
        int64_t a = sz == 8 ? (int64_t)rd_rm(&in, 8) : sz == 4 ? (int32_t)rd_rm(&in, 4) : (int16_t)rd_rm(&in, 2);
        __int128 full = (__int128)a * b;
        int64_t r = (int64_t)full;
        int64_t trunc = sz == 8 ? r : sz == 4 ? (int32_t)r : (int16_t)r;
        wr_reg(&in, in.reg, (uint64_t)r, sz);
        cpu.flags &= ~(CF | OF);
        if ((__int128)trunc != full)
            cpu.flags |= CF | OF;
        NEXT();
        return;
    }
    case 0x70: case 0x71: case 0x72: case 0x73: case 0x74: case 0x75: case 0x76: case 0x77:
    case 0x78: case 0x79: case 0x7A: case 0x7B: case 0x7C: case 0x7D: case 0x7E: case 0x7F: {
        int64_t rel = (int8_t)fetch8(&in);
        NEXT();
        if (cond(op & 15))
            cpu.rip += rel;
        return;
    }
    case 0x80: case 0x81: case 0x83: {
        int s = op == 0x80 ? 1 : sz;
        modrm(&in);
        uint64_t b = imm(&in, op == 0x81 ? (s == 2 ? 2 : 4) : 1);
        uint64_t r = alu(in.reg & 7, rd_rm(&in, s), b, s);
        if ((in.reg & 7) != 7)
            wr_rm(&in, r, s);
        NEXT();
        return;
    }
    case 0x84: case 0x85: {
        int s = op == 0x84 ? 1 : sz;
        modrm(&in);
        alu(4, rd_rm(&in, s), rd_reg(&in, in.reg, s), s);
        NEXT();
        return;
    }
    case 0x86: case 0x87: {
        int s = op == 0x86 ? 1 : sz;
        modrm(&in);
        uint64_t a = rd_rm(&in, s), b = rd_reg(&in, in.reg, s);
        wr_rm(&in, b, s);
        wr_reg(&in, in.reg, a, s);
        NEXT();
        return;
    }
    case 0x88: case 0x89: {
        int s = op == 0x88 ? 1 : sz;
        modrm(&in);
        wr_rm(&in, rd_reg(&in, in.reg, s), s);
        NEXT();
        return;
    }
    case 0x8A: case 0x8B: {
        int s = op == 0x8A ? 1 : sz;
        modrm(&in);
        wr_reg(&in, in.reg, rd_rm(&in, s), s);
        NEXT();
        return;
    }
    case 0x8D:                              /* lea */
        modrm(&in);
        {
            uint64_t a = in.rip_rel ? (uint64_t)in.ip + in.disp : in.ea;
            wr_reg(&in, in.reg, a, sz);
        }
        NEXT();
        return;
    case 0x8F:                              /* pop r/m */
        modrm(&in);
        NEXT();
        wr_rm(&in, pop(), 8);
        return;
    case 0x90:
        if (in.rex & 1) {                   /* xchg r8, rax */
            uint64_t t = cpu.r[8];
            wr_reg(&in, 8, cpu.r[RAX], sz);
            wr_reg(&in, RAX, t, sz);
        }
        NEXT();
        return;
    case 0x91: case 0x92: case 0x93: case 0x94: case 0x95: case 0x96: case 0x97: {
        int r = (op & 7) | ((in.rex & 1) << 3);
        uint64_t t = cpu.r[r];
        wr_reg(&in, r, cpu.r[RAX], sz);
        wr_reg(&in, RAX, t, sz);
        NEXT();
        return;
    }
    case 0x98:                              /* cbw, cwde, cdqe */
        if (sz == 8) cpu.r[RAX] = (uint64_t)(int64_t)(int32_t)cpu.r[RAX];
        else if (sz == 4) cpu.r[RAX] = (uint32_t)(int32_t)(int16_t)cpu.r[RAX];
        else wr_reg(&in, RAX, (uint64_t)(int64_t)(int8_t)cpu.r[RAX], 2);
        NEXT();
        return;
    case 0x99:                              /* cwd, cdq, cqo */
        if (sz == 8) cpu.r[RDX] = ((int64_t)cpu.r[RAX] < 0) ? ~0ULL : 0;
        else if (sz == 4) cpu.r[RDX] = ((int32_t)cpu.r[RAX] < 0) ? 0xFFFFFFFF : 0;
        else wr_reg(&in, RDX, ((int16_t)cpu.r[RAX] < 0) ? 0xFFFF : 0, 2);
        NEXT();
        return;
    case 0x9C: NEXT(); push(cpu.flags); return;
    case 0x9D: NEXT(); cpu.flags = (pop() & 0xCD5) | 0x202; return;
    case 0x9E: cpu.flags = (cpu.flags & ~0xD5ULL) | ((cpu.r[RAX] >> 8) & 0xD5); NEXT(); return;
    case 0x9F: wr_reg(&in, 4, (cpu.flags & 0xD5) | 2, 1); NEXT(); return;  /* lahf: ah */
    case 0xA4: case 0xA5: case 0xA6: case 0xA7: case 0xAA: case 0xAB: case 0xAC: case 0xAD: case 0xAE: case 0xAF:
        string_op(&in, op);
        NEXT();
        return;
    case 0xA8: alu(4, cpu.r[RAX], imm(&in, 1), 1); NEXT(); return;
    case 0xA9: alu(4, cpu.r[RAX], imm(&in, sz == 2 ? 2 : 4), sz); NEXT(); return;
    case 0xB0: case 0xB1: case 0xB2: case 0xB3: case 0xB4: case 0xB5: case 0xB6: case 0xB7:
        wr_reg(&in, (op & 7) | ((in.rex & 1) << 3), fetch8(&in), 1);
        NEXT();
        return;
    case 0xB8: case 0xB9: case 0xBA: case 0xBB: case 0xBC: case 0xBD: case 0xBE: case 0xBF: {
        int r = (op & 7) | ((in.rex & 1) << 3);
        uint64_t v = sz == 8 ? fetch64(&in) : sz == 4 ? fetch32(&in) : fetch16(&in);
        wr_reg(&in, r, v, sz);
        NEXT();
        return;
    }
    case 0xC0: case 0xC1: case 0xD0: case 0xD1: case 0xD2: case 0xD3: {
        int s = (op & 1) ? sz : 1;
        modrm(&in);
        unsigned count = op <= 0xC1 ? fetch8(&in) : op <= 0xD1 ? 1 : (unsigned)(cpu.r[RCX] & 0xFF);
        wr_rm(&in, shift(in.reg & 7, rd_rm(&in, s), count, s), s);
        NEXT();
        return;
    }
    case 0xC2: case 0xC3: {
        uint16_t extra = op == 0xC2 ? fetch16(&in) : 0;
        cpu.rip = pop();
        cpu.r[RSP] += extra;
        return;
    }
    case 0xC6: case 0xC7: {
        int s = op == 0xC6 ? 1 : sz;
        modrm(&in);
        uint64_t v = imm(&in, s == 8 ? 4 : s);
        wr_rm(&in, v, s);
        NEXT();
        return;
    }
    case 0xC9:                              /* leave */
        cpu.r[RSP] = cpu.r[RBP];
        cpu.r[RBP] = pop();
        NEXT();
        return;
    case 0xCC:
        stop("it stopped at a breakpoint (int 3)", in.start);
        return;
    case 0xCD: {
        uint8_t n = fetch8(&in);
        if (n == 0x29) {                    /* __fastfail */
            char msg[96];
            w_snprintf(msg, sizeof msg, "The program ended itself because something went wrong (fast fail %llu).",
                       (unsigned long long)cpu.r[RCX]);
            SYS3(SYS_MSGBOX, "x64 program", msg, RIBOS_MB_ICONERROR);
            ExitProcess(0xC0000409);
        }
        stop("an interrupt instruction", in.start);
        return;
    }
    case 0xE8: {                            /* call rel32 */
        int64_t rel = (int32_t)fetch32(&in);
        NEXT();
        uint64_t target = cpu.rip + rel;
        if (is_native(target)) {
            call_native(target, cpu.r[RSP] + 0x20);
            return;
        }
        push(cpu.rip);
        cpu.rip = target;
        return;
    }
    case 0xE9: { int64_t rel = (int32_t)fetch32(&in); NEXT(); cpu.rip += rel; return; }
    case 0xEB: { int64_t rel = (int8_t)fetch8(&in); NEXT(); cpu.rip += rel; return; }
    case 0xE3: {                            /* jrcxz */
        int64_t rel = (int8_t)fetch8(&in);
        NEXT();
        if (!(in.addr32 ? (uint32_t)cpu.r[RCX] : cpu.r[RCX]))
            cpu.rip += rel;
        return;
    }
    case 0xE2: {                            /* loop */
        int64_t rel = (int8_t)fetch8(&in);
        NEXT();
        if (--cpu.r[RCX])
            cpu.rip += rel;
        return;
    }
    case 0xF4: stop("a halt instruction", in.start); return;
    case 0xF5: cpu.flags ^= CF; NEXT(); return;
    case 0xF8: cpu.flags &= ~CF; NEXT(); return;
    case 0xF9: cpu.flags |= CF; NEXT(); return;
    case 0xFC: cpu.flags &= ~DF; NEXT(); return;
    case 0xFD: cpu.flags |= DF; NEXT(); return;
    case 0xF6: case 0xF7: {
        int s = op == 0xF6 ? 1 : sz;
        modrm(&in);
        int kind = in.reg & 7;
        if (kind == 0 || kind == 1) {       /* test */
            alu(4, rd_rm(&in, s), imm(&in, s == 8 ? 4 : s), s);
            NEXT();
            return;
        }
        uint64_t v = rd_rm(&in, s), m = mask_of(s);
        switch (kind) {
        case 2: wr_rm(&in, ~v & m, s); break;
        case 3: {
            uint64_t r = alu(5, 0, v, s);
            wr_rm(&in, r, s);
            break;
        }
        case 4: case 5: {                   /* mul, imul: rdx:rax = rax * r/m */
            uint64_t a = cpu.r[RAX] & m, lo, hi;
            if (s == 8) {
                if (kind == 4) {
                    unsigned __int128 p = (unsigned __int128)a * v;
                    lo = (uint64_t)p, hi = (uint64_t)(p >> 64);
                } else {
                    __int128 p = (__int128)(int64_t)a * (int64_t)v;
                    lo = (uint64_t)p, hi = (uint64_t)((unsigned __int128)p >> 64);
                }
            } else {
                int bits = s * 8;
                uint64_t p;
                if (kind == 4)
                    p = a * v;
                else {
                    int64_t sa = (int64_t)(a << (64 - bits)) >> (64 - bits), sv = (int64_t)(v << (64 - bits)) >> (64 - bits);
                    p = (uint64_t)(sa * sv);
                }
                lo = p & m;
                hi = (p >> bits) & m;
            }
            bool over = kind == 4 ? hi != 0 : (s == 8 ? hi != (uint64_t)((int64_t)lo >> 63)
                                                     : hi != (((lo & sign_of(s)) ? m : 0)));
            if (s == 1) {
                wr_reg(&in, RAX, lo | (hi << 8), 2);
            } else {
                wr_reg(&in, RAX, lo, s);
                wr_reg(&in, RDX, hi, s);
            }
            cpu.flags &= ~(CF | OF);
            if (over)
                cpu.flags |= CF | OF;
            break;
        }
        case 6: case 7: {                   /* div, idiv */
            if (!v)
                stop("it divided by zero", in.start);
            if (s == 8) {
                uint64_t q, r;
                if (kind == 6) {
                    if (!udiv128(cpu.r[RDX], cpu.r[RAX], v, &q, &r))
                        stop("a division overflowed", in.start);
                } else {
                    int64_t hi = (int64_t)cpu.r[RDX], lo = (int64_t)cpu.r[RAX], d = (int64_t)v;
                    if (hi != (lo >> 63)) {
                        bool neg = hi < 0;
                        uint64_t ahi = hi, alo = lo;
                        if (neg) {                  /* negate the 128-bit value */
                            alo = ~alo + 1;
                            ahi = ~ahi + (alo == 0);
                        }
                        uint64_t ad = d < 0 ? -(uint64_t)d : (uint64_t)d;
                        if (!udiv128(ahi, alo, ad, &q, &r))
                            stop("a division overflowed", in.start);
                        if (neg != (d < 0)) q = -q;
                        if (neg) r = -r;
                    } else {
                        if (lo == INT64_MIN && d == -1)
                            stop("a division overflowed", in.start);
                        q = (uint64_t)(lo / d);
                        r = (uint64_t)(lo % d);
                    }
                }
                cpu.r[RAX] = q;
                cpu.r[RDX] = r;
            } else {
                int bits = s * 8;
                uint64_t num = s == 1 ? (cpu.r[RAX] & 0xFFFF) : ((cpu.r[RDX] & m) << bits) | (cpu.r[RAX] & m);
                uint64_t q, r;
                if (kind == 6) {
                    q = num / v;
                    r = num % v;
                } else {
                    int nb = bits * 2;
                    int64_t sn = (int64_t)(num << (64 - nb)) >> (64 - nb);
                    int64_t sd = (int64_t)(v << (64 - bits)) >> (64 - bits);
                    q = (uint64_t)(sn / sd);
                    r = (uint64_t)(sn % sd);
                }
                if (s == 1) {
                    wr_reg(&in, RAX, (q & 0xFF) | ((r & 0xFF) << 8), 2);
                } else {
                    wr_reg(&in, RAX, q, s);
                    wr_reg(&in, RDX, r, s);
                }
            }
            break;
        }
        }
        NEXT();
        return;
    }
    case 0xFE: case 0xFF: {
        int s = op == 0xFE ? 1 : sz;
        modrm(&in);
        int kind = in.reg & 7;
        if (kind == 0 || kind == 1) {       /* inc, dec: CF stays */
            uint64_t cf = cpu.flags & CF;
            uint64_t r = alu(kind == 0 ? 0 : 5, rd_rm(&in, s), 1, s);
            cpu.flags = (cpu.flags & ~CF) | cf;
            wr_rm(&in, r, s);
            NEXT();
            return;
        }
        if (kind == 2 || kind == 4) {       /* call, jmp: indirect */
            uint64_t target = rd_rm(&in, 8);
            NEXT();
            if (is_native(target)) {
                if (kind == 2) {
                    call_native(target, cpu.r[RSP] + 0x20);
                } else {                    /* a tail call into ARM64 code */
                    call_native(target, cpu.r[RSP] + 0x28);
                    cpu.rip = pop();
                }
                return;
            }
            if (kind == 2)
                push(cpu.rip);
            cpu.rip = target;
            return;
        }
        if (kind == 6) {
            uint64_t v = rd_rm(&in, 8);
            NEXT();
            push(v);
            return;
        }
        stop("an unknown form of FF", in.start);
        return;
    }
    case 0x0F:
        break;
    default:
        stop("an instruction RibOS's x64 emulator does not know", in.start);
        return;
    }

    /* two-byte opcodes */
    op = fetch8(&in);
    if (op >= 0x80 && op <= 0x8F) {         /* jcc rel32 */
        int64_t rel = (int32_t)fetch32(&in);
        NEXT();
        if (cond(op & 15))
            cpu.rip += rel;
        return;
    }
    if (op >= 0x40 && op <= 0x4F) {         /* cmovcc */
        modrm(&in);
        uint64_t v = rd_rm(&in, sz);
        if (cond(op & 15))
            wr_reg(&in, in.reg, v, sz);
        else if (sz == 4)
            cpu.r[in.reg] &= 0xFFFFFFFF;
        NEXT();
        return;
    }
    if (op >= 0x90 && op <= 0x9F) {         /* setcc */
        modrm(&in);
        wr_rm(&in, cond(op & 15) ? 1 : 0, 1);
        NEXT();
        return;
    }
    if (op >= 0xC8 && op <= 0xCF) {         /* bswap */
        int r = (op & 7) | ((in.rex & 1) << 3);
        if (sz == 8)
            cpu.r[r] = __builtin_bswap64(cpu.r[r]);
        else
            cpu.r[r] = __builtin_bswap32((uint32_t)cpu.r[r]);
        NEXT();
        return;
    }
    switch (op) {
    case 0x05: stop("a system call", in.start); return;
    case 0x0B: stop("it reached an impossible place (ud2)", in.start); return;
    case 0x0D: case 0x18: case 0x19: case 0x1A: case 0x1B: case 0x1C: case 0x1D: case 0x1E: case 0x1F:
        modrm(&in);                         /* nop, prefetch */
        NEXT();
        return;
    case 0x31: {                            /* rdtsc: microseconds, roughly */
        uint64_t t = (uint64_t)(uint32_t)SYS0(SYS_TIME_MS) * 3000000ULL;
        cpu.r[RAX] = t & 0xFFFFFFFF;
        cpu.r[RDX] = t >> 32;
        NEXT();
        return;
    }
    case 0xA2: cpuid(); NEXT(); return;
    case 0xA3: case 0xAB: case 0xB3: case 0xBB: case 0xBA: {    /* bt, bts, btr, btc */
        modrm(&in);
        int kind;
        uint64_t bit;
        if (op == 0xBA) {
            kind = (in.reg & 7) - 4;
            bit = fetch8(&in);
        } else {
            kind = op == 0xA3 ? 0 : op == 0xAB ? 1 : op == 0xB3 ? 2 : 3;
            bit = rd_reg(&in, in.reg, sz);
        }
        int bits = sz * 8;
        uint64_t a;
        int64_t off = 0;
        if (in.has_ea && op != 0xBA) {      /* a bit string in memory */
            int64_t sbit = sz == 8 ? (int64_t)bit : sz == 4 ? (int32_t)bit : (int16_t)bit;
            off = (sbit >> (sz == 8 ? 6 : sz == 4 ? 5 : 4)) * sz;
            bit = (uint64_t)sbit & (bits - 1);
        } else {
            bit &= bits - 1;
        }
        uint64_t ea = in.has_ea ? addr(&in) + off : 0;
        a = in.has_ea ? rd_mem(ea, sz) : rd_reg(&in, in.rm, sz);
        cpu.flags = (cpu.flags & ~CF) | ((a >> bit) & 1 ? CF : 0);
        if (kind) {
            if (kind == 1) a |= 1ULL << bit;
            else if (kind == 2) a &= ~(1ULL << bit);
            else a ^= 1ULL << bit;
            if (in.has_ea)
                wr_mem(ea, a, sz);
            else
                wr_reg(&in, in.rm, a, sz);
        }
        NEXT();
        return;
    }
    case 0xA4: case 0xA5: case 0xAC: case 0xAD: {   /* shld, shrd */
        modrm(&in);
        unsigned count = (op == 0xA4 || op == 0xAC) ? fetch8(&in) : (unsigned)(cpu.r[RCX] & 0xFF);
        count &= sz == 8 ? 63 : 31;
        uint64_t d = rd_rm(&in, sz), s = rd_reg(&in, in.reg, sz), m = mask_of(sz);
        int bits = sz * 8;
        if (count) {
            uint64_t r;
            if (op <= 0xA5) {
                r = ((d << count) | (s >> (bits - count))) & m;
                cpu.flags = (cpu.flags & ~CF) | ((d >> (bits - count)) & 1 ? CF : 0);
            } else {
                r = ((d >> count) | (s << (bits - count))) & m;
                cpu.flags = (cpu.flags & ~CF) | ((d >> (count - 1)) & 1 ? CF : 0);
            }
            set_szp(r, sz);
            wr_rm(&in, r, sz);
        }
        NEXT();
        return;
    }
    case 0xAE: {
        modrm(&in);
        int kind = in.reg & 7;
        if (!in.has_ea) {                   /* fences */
            NEXT();
            return;
        }
        if (kind == 2)
            cpu.mxcsr = (uint32_t)rd_mem(addr(&in), 4);
        else if (kind == 3)
            wr_mem(addr(&in), cpu.mxcsr, 4);
        else if (kind != 7)
            stop("an fxsave or similar instruction", in.start);
        NEXT();
        return;
    }
    case 0xAF: {                            /* imul r, r/m */
        modrm(&in);
        int64_t a = sz == 8 ? (int64_t)cpu.r[in.reg] : sz == 4 ? (int32_t)cpu.r[in.reg] : (int16_t)cpu.r[in.reg];
        int64_t b = sz == 8 ? (int64_t)rd_rm(&in, 8) : sz == 4 ? (int32_t)rd_rm(&in, 4) : (int16_t)rd_rm(&in, 2);
        __int128 full = (__int128)a * b;
        int64_t r = (int64_t)full;
        int64_t trunc = sz == 8 ? r : sz == 4 ? (int32_t)r : (int16_t)r;
        wr_reg(&in, in.reg, (uint64_t)r, sz);
        cpu.flags &= ~(CF | OF);
        if ((__int128)trunc != full)
            cpu.flags |= CF | OF;
        NEXT();
        return;
    }
    case 0xB0: case 0xB1: {                 /* cmpxchg */
        int s = op == 0xB0 ? 1 : sz;
        modrm(&in);
        uint64_t d = rd_rm(&in, s);
        alu(7, cpu.r[RAX], d, s);
        if (cpu.flags & ZF)
            wr_rm(&in, rd_reg(&in, in.reg, s), s);
        else
            wr_reg(&in, RAX, d, s);
        NEXT();
        return;
    }
    case 0xB6: case 0xB7: case 0xBE: case 0xBF: {   /* movzx, movsx */
        modrm(&in);
        int from = (op & 1) ? 2 : 1;
        uint64_t v = rd_rm(&in, from);
        if (op >= 0xBE)
            v = from == 1 ? (uint64_t)(int64_t)(int8_t)v : (uint64_t)(int64_t)(int16_t)v;
        wr_reg(&in, in.reg, v, sz);
        NEXT();
        return;
    }
    case 0xB8: {                            /* popcnt */
        modrm(&in);
        uint64_t v = rd_rm(&in, sz);
        wr_reg(&in, in.reg, __builtin_popcountll(v), sz);
        cpu.flags &= ~(CF | OF | SF | PF | AF | ZF);
        if (!v)
            cpu.flags |= ZF;
        NEXT();
        return;
    }
    case 0xBC: case 0xBD: {                 /* bsf, bsr, tzcnt, lzcnt */
        modrm(&in);
        uint64_t v = rd_rm(&in, sz);
        int bits = sz * 8;
        if (in.rep == 0xF3) {
            uint64_t r = !v ? (uint64_t)bits : op == 0xBC ? (uint64_t)__builtin_ctzll(v)
                                                         : (uint64_t)(__builtin_clzll(v) - (64 - bits));
            wr_reg(&in, in.reg, r, sz);
            cpu.flags = (cpu.flags & ~(CF | ZF)) | (!v ? CF : 0) | (r == 0 ? ZF : 0);
        } else if (!v) {
            cpu.flags |= ZF;
        } else {
            cpu.flags &= ~ZF;
            wr_reg(&in, in.reg, op == 0xBC ? (uint64_t)__builtin_ctzll(v) : (uint64_t)(63 - __builtin_clzll(v)), sz);
        }
        NEXT();
        return;
    }
    case 0xC0: case 0xC1: {                 /* xadd */
        int s = op == 0xC0 ? 1 : sz;
        modrm(&in);
        uint64_t d = rd_rm(&in, s), r = rd_reg(&in, in.reg, s);
        uint64_t sum = alu(0, d, r, s);
        wr_reg(&in, in.reg, d, s);
        wr_rm(&in, sum, s);
        NEXT();
        return;
    }
    case 0xC3:                              /* movnti */
        modrm(&in);
        wr_mem(addr(&in), rd_reg(&in, in.reg, sz), sz);
        NEXT();
        return;
    case 0xC7: {                            /* cmpxchg16b / cmpxchg8b */
        modrm(&in);
        uint64_t a = addr(&in);
        if (sz == 8) {
            uint64_t *m = (uint64_t *)a;
            if (m[0] == cpu.r[RAX] && m[1] == cpu.r[RDX]) {
                m[0] = cpu.r[RBX];
                m[1] = cpu.r[RCX];
                cpu.flags |= ZF;
            } else {
                cpu.r[RAX] = m[0];
                cpu.r[RDX] = m[1];
                cpu.flags &= ~ZF;
            }
        } else {
            uint64_t v = rd_mem(a, 8), cmp = (cpu.r[RDX] << 32) | (uint32_t)cpu.r[RAX];
            if (v == cmp) {
                wr_mem(a, (cpu.r[RCX] << 32) | (uint32_t)cpu.r[RBX], 8);
                cpu.flags |= ZF;
            } else {
                cpu.r[RAX] = (uint32_t)v;
                cpu.r[RDX] = v >> 32;
                cpu.flags &= ~ZF;
            }
        }
        NEXT();
        return;
    }
    case 0x38: case 0x3A: {
        uint8_t op3 = fetch8(&in);
        if (op == 0x3A && in.opsize && (op3 == 0x0A || op3 == 0x0B)) {     /* roundss/sd */
            modrm(&in);
            xmm_t s;
            rd_xmm_rm(&in, &s, op3 == 0x0B ? 8 : 4);
            int mode = fetch8(&in);
            int m = (mode & 4) ? (cpu.mxcsr >> 13) & 3 : mode & 3;
            if (op3 == 0x0B)
                cpu.x[in.reg].df[0] = round_mode(s.df[0], m);
            else
                cpu.x[in.reg].f[0] = (float)round_mode(s.f[0], m);
            NEXT();
            return;
        }
        stop("an SSE4 or later instruction", in.start);
        return;
    }
    }
    sse(&in, op);
    NEXT();
#undef NEXT
}

static void run(void)
{
    while (cpu.rip != MAGIC_RET)
        step();
}

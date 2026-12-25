/*
 * TLCS-900/H CPU of the Neo Geo Pocket.
 *
 * The instruction handlers and decode tables come from RACE:
 *   Emulator for tlcs-900H, originally based on a disassembler for neogeo
 *   pocket color roms. Judge_, Flavor, Thor and others.
 * They were changed for microcontrollers: all state is in one struct, registers
 * are found by calculation instead of 3 KB of pointer tables, only one program
 * counter is kept, and errors found by comparing every instruction with
 * Beetle NGP were corrected.
 *
 * This program is free software; you can redistribute it and/or modify it
 * under the terms of the GNU General Public License as published by the Free
 * Software Foundation; either version 2 of the License, or (at your option)
 * any later version.
 */
#include "ngp_int.h"

cpu_t ngp_cpu;

typedef int (*op_t)(cpu_t *c);

#define CF 0x01
#define NF 0x02
#define VF 0x04
#define HF 0x10
#define ZF 0x40
#define SF 0x80

#define mem             (c->mem)
#define memB            (c->memB)
#define memW            (c->memW)
#define memL            (c->memL)
#define regB            (c->rp.b)
#define regW            (c->rp.w)
#define regL            (c->rp.l)
#define opcode          (c->opcode)
#define lastbyte        (c->lastbyte)
#define F2              (c->f2)
#define my_pc           (c->pc)
#define gen_regsSR      (c->sr)
#define gen_regsPC      ((uint32_t)((uintptr_t)c->pc - c->pcdelta))
#define gen_regsXIX     (c->r[16])
#define gen_regsXIY     (c->r[17])
#define gen_regsXIZ     (c->r[18])
#define gen_regsXSP     (c->r[19])
#define cregsB          (c->cB)
#define cregsW          ((uint16_t **)c->cR)
#define cregsL          ((uint32_t **)c->cR)
#define PRB(x)          prb(c, (x))
#define PRW(x)          ((uint16_t *)(void *)prb(c, (x) & 0xFE))
#define PRL(x)          ((uint32_t *)(void *)prb(c, (x) & 0xFC))
static inline uint8_t *prb(cpu_t *c, unsigned code)
{
    return c->rbase[code >> 4] + (code & 15);
}
// the register pair around a register
#define WPTR(p)         ((uint16_t *)((uintptr_t)(p) & ~(uintptr_t)1))
#define LPTR(p)         ((uint32_t *)((uintptr_t)(p) & ~(uintptr_t)3))
#define SETPC(x)        ngp_cpu_setpc(c, (x))
#define ADDCLOCKS(n)    (c->icount -= (n) << c->shift)

#define mem_readB       ngp_r8
#define mem_readW       ngp_r16
#define mem_readL       ngp_r32
#define mem_writeB      ngp_w8
#define mem_writeW      ngp_w16
#define mem_writeL      ngp_w32

void NGP_RAMFUNC(ngp_cpu_setpc)(cpu_t *c, uint32_t a)
{
    const uint8_t *p;

    a &= 0xFFFFFF;
    p = (a - 0x200000 < ngp_rom_size && a < 0x400000) ? ngp_rom + (a - 0x200000) : ngp_code(a);
    c->pc = p;
    c->pcdelta = (uintptr_t)p - a;
}

void NGP_RAMFUNC(ngp_cpu_banks)(cpu_t *c)
{
    unsigned bank = (c->sr >> 8) & 3;
    uint8_t *b = (uint8_t *)&c->r[bank * 4];

    c->rbase[0xD] = (uint8_t *)&c->r[((bank - 1) & 3) * 4];
    c->rbase[0xE] = b;
    c->cR[0] = b;
    c->cR[1] = b + 4;
    c->cR[2] = b + 8;
    c->cR[3] = b + 12;
    c->cB[0] = b + 1;
    c->cB[1] = b;
    c->cB[2] = b + 5;
    c->cB[3] = b + 4;
    c->cB[4] = b + 9;
    c->cB[5] = b + 8;
    c->cB[6] = b + 13;
    c->cB[7] = b + 12;
}
#define set_cregs()     ngp_cpu_banks(c)

static inline uint8_t readbyte_(cpu_t *c)
{
    return *c->pc++;
}
static inline uint16_t readword_(cpu_t *c)
{
    const uint8_t *p = c->pc;
    c->pc = p + 2;
    return p[0] | (p[1] << 8);
}
static inline uint32_t read24_(cpu_t *c)
{
    const uint8_t *p = c->pc;
    c->pc = p + 3;
    return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16);
}
static inline uint32_t readlong_(cpu_t *c)
{
    const uint8_t *p = c->pc;
    c->pc = p + 4;
    return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline uint8_t readbyteSetLastbyte_(cpu_t *c)
{
    const uint8_t *p = c->pc;
    c->pc = p + 2;
    lastbyte = p[1];
    return p[0];
}
static inline uint16_t readwordSetLastbyte_(cpu_t *c)
{
    const uint8_t *p = c->pc;
    c->pc = p + 3;
    lastbyte = p[2];
    return p[0] | (p[1] << 8);
}
static inline uint32_t read24SetLastbyte_(cpu_t *c)
{
    const uint8_t *p = c->pc;
    c->pc = p + 4;
    lastbyte = p[3];
    return p[0] | (p[1] << 8) | ((uint32_t)p[2] << 16);
}
#define readbyte()              readbyte_(c)
#define readword()              readword_(c)
#define read24()                read24_(c)
#define readlong()              readlong_(c)
#define readbyteSetLastbyte()   readbyteSetLastbyte_(c)
#define readwordSetLastbyte()   readwordSetLastbyte_(c)
#define read24SetLastbyte()     read24SetLastbyte_(c)

/* JP: loops as well */
#define doJumpTo(x)     do { const uint8_t *from_ = c->pc; SETPC(x); if ((uintptr_t)from_ - (uintptr_t)c->pc < 128) wait_loop(c); } while (0)
#define doJumpByte()    do { int d8_ = (int8_t)readbyte(); c->pc += d8_; if (d8_ < 0) wait_loop(c); } while (0)
#define in_ram(a)       ((a) - 0x4000u < 0x3000)

/* Two loops that do write, but can be skipped as well, seen at their start:
     INC n,(counter)   CP (flag),#   JR Z/NZ      counts how long it waits
     SRL (flag)        JR NC                      waits for a bit in the flag  */
static void writing_loop(cpu_t *c)
{
    const uint8_t *p = c->pc;
    int turn = c->loop_ic - c->icount;
    bool same = turn == c->loop_turn;
    uint32_t a, b, n;

    c->loop_ic = c->icount;
    c->loop_turn = turn;
    c->loop_n = 0;
    c->effect = 0;
    /* two turns of the same length: nothing came between */
    if (!same || turn <= 0 || c->icount <= turn)
        return;
    a = p[1] | p[2] << 8;
    if (p[0] == 0xC1) {
        if (p[3] != 0x7F || p[4] != 0x6F || p[5] != 0xFA || !in_ram(a) || ngp_ram[a - 0x4000])
            return;
        n = 0;
    } else if (p[0] == 0xD1 || p[0] == 0xD2) {
        if (p[0] == 0xD2)
            a |= p[3] << 16, p++;
        p += 3;
        if ((*p & 0xF8) != 0x60)
            return;
        n = *p & 7 ? *p & 7 : 8;
        p++;
        b = p[1] | p[2] << 8;
        if (p[0] == 0xC2)
            b |= p[3] << 16, p++;
        else if (p[0] != 0xC1)
            return;
        if (p[3] != 0x3F || (p[5] != 0x66 && p[5] != 0x6E) || p + 7 + (int8_t)p[6] != c->pc)
            return;
        if (!in_ram(a) || !in_ram(a + 1) || !in_ram(b) || b - a < 2)
            return;
    } else {
        return;
    }
    turn = (unsigned)(c->icount - 1) / (unsigned)turn;
    c->icount -= turn * c->loop_turn;
    c->loop_ic = c->icount;
    if (n)
        ngp_w16(a, ngp_r16(a) + turn * n);
    c->effect = 0;
}

/* A jump back. When a whole turn of a loop has changed no register and written
   nothing, all further turns are the same until the next event, which is at the
   end of this slice at the earliest. They are skipped, to the exact clock. */
static void NGP_RAMFUNC(wait_loop)(cpu_t *c)
{
    int i, turn;

#ifdef NGP_NO_SKIP      /* to compare with */
    return;
#endif
    if (c->pc != c->loop_pc || c->effect) {
        if (c->pc == c->loop_pc && c->pc[0] - 0xC1u <= 0xD2 - 0xC1u) {
            writing_loop(c);
            return;
        }
        c->loop_pc = c->pc;
        c->loop_n = 0;
        c->effect = 0;
        c->loop_ic = c->icount;
        return;
    }
    turn = c->loop_ic - c->icount;
    c->loop_ic = c->icount;
    if (++c->loop_n < 2)
        return;
    if (c->loop_n == 2) {
        for (i = 0; i < 20; i++)
            c->loop_r[i] = c->r[i];
        c->loop_sr = c->sr;
        c->loop_turn = turn;
        return;
    }
    c->loop_n = 1;
    /* two turns of the same length: nothing came between */
    if (c->loop_sr != c->sr || turn != c->loop_turn)
        return;
    for (i = 0; i < 20; i++)
        if (c->loop_r[i] != c->r[i])
            return;
    if (turn > 0 && c->icount > turn)
        c->icount -= (unsigned)(c->icount - 1) / (unsigned)turn * turn;
    c->loop_ic = c->icount;
}

#define skipJumpByte()  (c->pc += 1)
#define doJumpWord()    do { int16_t d16_ = (int16_t)readword(); c->pc += d16_; } while (0)
#define skipJumpWord()  (c->pc += 2)

/* S and V differ */
#define SXORV()         (((gen_regsSR >> 5) ^ gen_regsSR) & VF)
#define cond1()         SXORV()
#define cond2()         ((gen_regsSR & ZF) || SXORV())
#define cond3()         (gen_regsSR & (ZF|CF))
#define cond4()         (gen_regsSR & VF)
#define cond5()         (gen_regsSR & SF)
#define cond6()         (gen_regsSR & ZF)
#define cond7()         (gen_regsSR & CF)
#define cond9()         (!SXORV())
#define notCond9()      SXORV()
#define condA()         (!cond2())
#define notCondA()      cond2()
#define condB()         (!(gen_regsSR & (ZF|CF)))
#define notCondB()      (gen_regsSR & (ZF|CF))
#define condC()         (!(gen_regsSR & VF))
#define notCondC()      (gen_regsSR & VF)
#define condD()         (!(gen_regsSR & SF))
#define notCondD()      (gen_regsSR & SF)
#define condE()         (!(gen_regsSR & ZF))
#define notCondE()      (gen_regsSR & ZF)
#define condF()         (!(gen_regsSR & CF))
#define notCondF()      (gen_regsSR & CF)

#define valCond0()      0
#define valCond1()      (cond1() ? 1 : 0)
#define valCond2()      (cond2() ? 1 : 0)
#define valCond3()      (cond3() ? 1 : 0)
#define valCond4()      (cond4() ? 1 : 0)
#define valCond5()      (cond5() ? 1 : 0)
#define valCond6()      (cond6() ? 1 : 0)
#define valCond7()      (cond7() ? 1 : 0)
#define valCond8()      1
#define valCond9()      (cond9() ? 1 : 0)
#define valCondA()      (condA() ? 1 : 0)
#define valCondB()      (condB() ? 1 : 0)
#define valCondC()      (condC() ? 1 : 0)
#define valCondD()      (condD() ? 1 : 0)
#define valCondE()      (condE() ? 1 : 0)
#define valCondF()      (condF() ? 1 : 0)

/* V = 1 for an even number of ones */
static inline uint32_t evenbits(uint32_t j)
{
    j ^= j >> 16;
    j ^= j >> 8;
    j ^= j >> 4;
    return ((0x9669u >> (j & 15)) & 1) << 2;
}
#define parityB(j)      (gen_regsSR = (gen_regsSR & ~VF) | evenbits((uint8_t)(j)))
#define parityW(j)      (gen_regsSR = (gen_regsSR & ~VF) | evenbits((uint16_t)(j)))
#define parityL(j)      (gen_regsSR = (gen_regsSR & ~VF) | evenbits(j))

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// arithmetic ////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define NOINLINE __attribute__((noinline))
#define ARITH (SF|ZF|HF|VF|NF|CF)

// Adds with carry in, sets all flags
#define ADD_FN(name, T, bits, half)                                          \
static NOINLINE T NGP_RAMFUNC(name##_)(cpu_t *c, uint32_t i, uint32_t j, uint32_t cy) \
{                                                                            \
    uint32_t r = (T)(i + j + cy);                                            \
    uint32_t car = (i & j) | ((i | j) & ~r);                                 \
    uint32_t f = gen_regsSR & ~ARITH;                                        \
    f |= (r >> (bits - 8)) & SF;                                             \
    if (!r) f |= ZF;                                                         \
    if (half) f |= (i ^ j ^ r) & HF;                                         \
    f |= (((i ^ r) & (j ^ r)) >> (bits - 1) & 1) << 2;                       \
    f |= (car >> (bits - 1)) & CF;                                           \
    gen_regsSR = f;                                                          \
    return r;                                                                \
}
#define SUB_FN(name, T, bits, half)                                          \
static NOINLINE T NGP_RAMFUNC(name##_)(cpu_t *c, uint32_t i, uint32_t j, uint32_t cy) \
{                                                                            \
    uint32_t r = (T)(i - j - cy);                                            \
    uint32_t bor = (~i & j) | ((~i | j) & r);                                \
    uint32_t f = (gen_regsSR & ~ARITH) | NF;                                 \
    f |= (r >> (bits - 8)) & SF;                                             \
    if (!r) f |= ZF;                                                         \
    if (half) f |= (i ^ j ^ r) & HF;                                         \
    f |= (((i ^ j) & (i ^ r)) >> (bits - 1) & 1) << 2;                       \
    f |= (bor >> (bits - 1)) & CF;                                           \
    gen_regsSR = f;                                                          \
    return r;                                                                \
}
ADD_FN(AddB, uint8_t, 8, 1)
ADD_FN(AddW, uint16_t, 16, 1)
ADD_FN(AddL, uint32_t, 32, 0)
SUB_FN(SubB, uint8_t, 8, 1)
SUB_FN(SubW, uint16_t, 16, 1)
SUB_FN(SubL, uint32_t, 32, 0)
#define MyAddB(i, j)    AddB_(c, i, j, 0)
#define MyAddW(i, j)    AddW_(c, i, j, 0)
#define MyAddL(i, j)    AddL_(c, i, j, 0)
#define MyAdcB(i, j)    AddB_(c, i, j, gen_regsSR & CF)
#define MyAdcW(i, j)    AddW_(c, i, j, gen_regsSR & CF)
#define MyAdcL(i, j)    AddL_(c, i, j, gen_regsSR & CF)
#define MySubB(i, j)    SubB_(c, i, j, 0)
#define MySubW(i, j)    SubW_(c, i, j, 0)
#define MySubL(i, j)    SubL_(c, i, j, 0)
#define MySbcB(i, j)    SubB_(c, i, j, gen_regsSR & CF)
#define MySbcW(i, j)    SubW_(c, i, j, gen_regsSR & CF)
#define MySbcL(i, j)    SubL_(c, i, j, gen_regsSR & CF)

// S, Z and parity of a result
static NOINLINE uint8_t NGP_RAMFUNC(FlagsB_)(cpu_t *c, uint32_t r, uint32_t extra)
{
    uint32_t f = (gen_regsSR & ~ARITH) | extra;

    r = (uint8_t)r;
    f |= r & SF;
    if (!r) f |= ZF;
    gen_regsSR = f | evenbits(r);
    return r;
}
static NOINLINE uint16_t NGP_RAMFUNC(FlagsW_)(cpu_t *c, uint32_t r, uint32_t extra)
{
    uint32_t f = (gen_regsSR & ~ARITH) | extra;

    r = (uint16_t)r;
    f |= (r >> 8) & SF;
    if (!r) f |= ZF;
    gen_regsSR = f | evenbits(r);
    return r;
}
// The parity flag is undefined for long words
static NOINLINE uint32_t NGP_RAMFUNC(FlagsL_)(cpu_t *c, uint32_t r, uint32_t extra)
{
    uint32_t f = (gen_regsSR & ~ARITH) | extra;

    f |= (r >> 24) & SF;
    if (!r) f |= ZF;
    gen_regsSR = f;
    return r;
}
#define MyAndB(i, j)    FlagsB_(c, (i) & (j), HF)
#define MyAndW(i, j)    FlagsW_(c, (i) & (j), HF)
#define MyAndL(i, j)    FlagsL_(c, (i) & (j), HF)
#define MyOrB(i, j)     FlagsB_(c, (i) | (j), 0)
#define MyOrW(i, j)     FlagsW_(c, (i) | (j), 0)
#define MyOrL(i, j)     FlagsL_(c, (i) | (j), 0)
#define MyXorB(i, j)    FlagsB_(c, (i) ^ (j), 0)
#define MyXorW(i, j)    FlagsW_(c, (i) ^ (j), 0)
#define MyXorL(i, j)    FlagsL_(c, (i) ^ (j), 0)

// Shifts and rotates. A count of 0 means 16. Every step takes two clocks.
static inline unsigned shcount(cpu_t *c, unsigned nr)
{
    nr &= 15;
    if (!nr) nr = 16;
    ADDCLOCKS(2 * nr);
    return nr;
}
#define SHIFT_FN(sz, T, bits)                                                \
static T MyRlc##sz##_(cpu_t *c, T i, unsigned nr)                            \
{                                                                            \
    nr = shcount(c, nr) & (bits - 1);                                        \
    if (nr) i = (T)((i << nr) | (i >> (bits - nr)));                         \
    return Flags##sz##_(c, i, i & 1);                                        \
}                                                                            \
static T MyRrc##sz##_(cpu_t *c, T i, unsigned nr)                            \
{                                                                            \
    nr = shcount(c, nr) & (bits - 1);                                        \
    if (nr) i = (T)((i >> nr) | (i << (bits - nr)));                         \
    return Flags##sz##_(c, i, (i >> (bits - 1)) & 1);                        \
}                                                                            \
static T MyRl##sz##_(cpu_t *c, T i, unsigned nr)                             \
{                                                                            \
    unsigned cy = gen_regsSR & CF, n;                                        \
    for (nr = shcount(c, nr); nr; nr--) {                                    \
        n = (i >> (bits - 1)) & 1;                                           \
        i = (T)((i << 1) | cy);                                              \
        cy = n;                                                              \
    }                                                                        \
    return Flags##sz##_(c, i, cy);                                           \
}                                                                            \
static T MyRr##sz##_(cpu_t *c, T i, unsigned nr)                             \
{                                                                            \
    unsigned cy = gen_regsSR & CF, n;                                        \
    for (nr = shcount(c, nr); nr; nr--) {                                    \
        n = i & 1;                                                           \
        i = (T)((i >> 1) | ((T)cy << (bits - 1)));                           \
        cy = n;                                                              \
    }                                                                        \
    return Flags##sz##_(c, i, cy);                                           \
}                                                                            \
static T MySla##sz##_(cpu_t *c, T i, unsigned nr)                            \
{                                                                            \
    uint32_t v = (uint32_t)i << (shcount(c, nr) - 1);                        \
    return Flags##sz##_(c, (T)(v << 1), (v >> (bits - 1)) & 1);              \
}                                                                            \
static T MySrl##sz##_(cpu_t *c, T i, unsigned nr)                            \
{                                                                            \
    uint32_t v = (uint32_t)i >> (shcount(c, nr) - 1);                        \
    return Flags##sz##_(c, (T)(v >> 1), v & 1);                              \
}                                                                            \
static T MySra##sz##_(cpu_t *c, T i, unsigned nr)                            \
{                                                                            \
    int32_t v = (int32_t)((uint32_t)i << (32 - bits)) >> (32 - bits);        \
    v >>= shcount(c, nr) - 1;                                                \
    return Flags##sz##_(c, (T)(v >> 1), v & 1);                              \
}
SHIFT_FN(B, uint8_t, 8)
SHIFT_FN(W, uint16_t, 16)
SHIFT_FN(L, uint32_t, 32)
#define MyRlcB(i, n)    MyRlcB_(c, i, n)
#define MyRlcW(i, n)    MyRlcW_(c, i, n)
#define MyRlcL(i, n)    MyRlcL_(c, i, n)
#define MyRrcB(i, n)    MyRrcB_(c, i, n)
#define MyRrcW(i, n)    MyRrcW_(c, i, n)
#define MyRrcL(i, n)    MyRrcL_(c, i, n)
#define MyRlB(i, n)     MyRlB_(c, i, n)
#define MyRlW(i, n)     MyRlW_(c, i, n)
#define MyRlL(i, n)     MyRlL_(c, i, n)
#define MyRrB(i, n)     MyRrB_(c, i, n)
#define MyRrW(i, n)     MyRrW_(c, i, n)
#define MyRrL(i, n)     MyRrL_(c, i, n)
#define MySlaB(i, n)    MySlaB_(c, i, n)
#define MySlaW(i, n)    MySlaW_(c, i, n)
#define MySlaL(i, n)    MySlaL_(c, i, n)
#define MySrlB(i, n)    MySrlB_(c, i, n)
#define MySrlW(i, n)    MySrlW_(c, i, n)
#define MySrlL(i, n)    MySrlL_(c, i, n)
#define MySraB(i, n)    MySraB_(c, i, n)
#define MySraW(i, n)    MySraW_(c, i, n)
#define MySraL(i, n)    MySraL_(c, i, n)

static uint16_t myDivB_(cpu_t *c, uint32_t i, uint32_t j)
{
    uint32_t q, r;

    gen_regsSR |= VF;
    if (!j)
        return (uint16_t)((i << 8) | ((i >> 8) ^ 0xFF));
    q = i / j;
    r = i - q * j;
    if (q <= 0xFF)
        gen_regsSR &= ~VF;
    return (uint16_t)((q & 0xFF) | (r << 8));
}
static uint32_t myDivW_(cpu_t *c, uint32_t i, uint32_t j)
{
    uint32_t q, r;

    gen_regsSR |= VF;
    if (!j)
        return (i << 16) | ((i >> 16) ^ 0xFFFF);
    q = i / j;
    r = i - q * j;
    if (q <= 0xFFFF)
        gen_regsSR &= ~VF;
    return (q & 0xFFFF) | (r << 16);
}
static uint16_t myDivsB_(cpu_t *c, int32_t i, int32_t j)
{
    int32_t q, r;

    gen_regsSR |= VF;
    if (!j)
        return (uint16_t)(((uint32_t)i << 8) | (((uint32_t)i >> 8 & 0xFF) ^ 0xFF));
    q = i / j;
    r = i - q * j;
    if (q <= 0xFF)
        gen_regsSR &= ~VF;
    return (uint16_t)((q & 0xFF) | ((uint32_t)r << 8));
}
static uint32_t myDivsW_(cpu_t *c, int32_t i, int32_t j)
{
    int32_t q, r;

    gen_regsSR |= VF;
    if (!j)
        return ((uint32_t)i << 16) | ((uint32_t)i >> 16 ^ 0xFFFF);
    if (j == -1 && i == INT32_MIN)
        return 0;
    q = i / j;
    r = i - q * j;
    if (q <= 0xFFFF)
        gen_regsSR &= ~VF;
    return ((uint32_t)q & 0xFFFF) | ((uint32_t)r << 16);
}
#define myDivB(i, j)    myDivB_(c, i, j)
#define myDivW(i, j)    myDivW_(c, i, j)
#define myDivsB(i, j)   myDivsB_(c, i, j)
#define myDivsW(i, j)   myDivsW_(c, i, j)

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// LD ////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int NGP_RAMFUNC(ldRrB)(cpu_t *c)
{
    *cregsB[lastbyte&7] = *regB;
    return 4;
}
static int NGP_RAMFUNC(ldRrW)(cpu_t *c)
{
    *cregsW[lastbyte&7] = *regW;
    return 4;
}
static int NGP_RAMFUNC(ldRrL)(cpu_t *c)
{
    *cregsL[lastbyte&7] = *regL;
    return 4;
}
static int NGP_RAMFUNC(ldrRB)(cpu_t *c)
{
    *regB = *cregsB[lastbyte&7];
    return 4;
}
static int ldrRW(cpu_t *c)
{
    *regW = *cregsW[lastbyte&7];
    return 4;
}
static int ldrRL(cpu_t *c)
{
    *regL = *cregsL[lastbyte&7];
    return 4;
}
static int ldr3B(cpu_t *c)
{
    *regB = lastbyte&7;
    return 4;
}
static int ldr3W(cpu_t *c)
{
    *regW = lastbyte&7;
    return 4;
}
static int ldr3L(cpu_t *c)
{
    *regL = lastbyte&7;
    return 4;
}
static int NGP_RAMFUNC(ldRIB)(cpu_t *c)
{
    *cregsB[opcode&7] = readbyte();
    return 2;
}
static int NGP_RAMFUNC(ldRIW)(cpu_t *c)
{
    *cregsW[opcode&7] = readword();
    return 3;
}
static int ldRIL(cpu_t *c)
{
    *cregsL[opcode&7] = readlong();
    return 5;
}
static int ldrIB(cpu_t *c)
{
    *regB = readbyte();
    return 4;
}
static int ldrIW(cpu_t *c)
{
    *regW = readword();
    return 4;
}
static int ldrIL(cpu_t *c)
{
    *regL = readlong();
    return 6;
}
static int ldRM00(cpu_t *c)
{
    *cregsB[lastbyte&7] = memB;
    return 4;
}
static int ldRM10(cpu_t *c)
{
    *cregsW[lastbyte&7] = memW;
    return 4;
}
static int ldRM20(cpu_t *c)
{
    *cregsL[lastbyte&7] = memL;
    return 6;
}
static int ldMR30B(cpu_t *c)
{
    mem_writeB(mem,*cregsB[lastbyte&7]);
    return 4;
}
static int ldMR30W(cpu_t *c)
{
    mem_writeW(mem,*cregsW[lastbyte&7]);
    return 4;
}
static int ldMR30L(cpu_t *c)
{
    mem_writeL(mem,*cregsL[lastbyte&7]);
    return 6;
}
static int ld8I(cpu_t *c)
{
    unsigned int num8 = readbyte();
    mem_writeB(num8,readbyte());
    return 5;
}
static int ldw8I(cpu_t *c)
{
    unsigned int num8 = readbyte();
    mem_writeW(num8,readword());
    return 6;
}
static int NGP_RAMFUNC(ldMI30)(cpu_t *c)
{
    mem_writeB(mem,readbyte());
    return 5;
}
static int ldwMI30(cpu_t *c)
{
    mem_writeW(mem,readword());
    return 6;
}
static int ld16M00(cpu_t *c)
{
    mem_writeB(readword(),memB);
    return 8;
}
static int ldw16M10(cpu_t *c)
{
    mem_writeW(readword(),memW);
    return 8;
}
static int ldM1630(cpu_t *c)
{
    mem_writeB(mem,mem_readB(readword()));
    return 8;
}
static int ldwM1630(cpu_t *c)
{
    mem_writeW(mem,mem_readW(readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// PUSH //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define NG_PUSH_BYTE(src,s) mem_writeB(--gen_regsXSP,src); return s;
#define NG_PUSH_WORD(src,s) mem_writeW(gen_regsXSP-=2,src); return s;
#define NG_PUSH_LONG(src,s) mem_writeL(gen_regsXSP-=4,src); return s;

static int pushsr(cpu_t *c)
{
    NG_PUSH_WORD((unsigned short)gen_regsSR&0x0000ffff, 4);
}
static int pushF(cpu_t *c)
{
    NG_PUSH_BYTE((unsigned char)gen_regsSR&0x000000ff, 3);
}
static int pushA(cpu_t *c)
{
    NG_PUSH_BYTE(*cregsB[1], 3);
}
static int pushRW(cpu_t *c)
{
    NG_PUSH_WORD(*cregsW[opcode&7], 3);
}
static int NGP_RAMFUNC(pushRL)(cpu_t *c)
{
    NG_PUSH_LONG(*cregsL[opcode&7], 5);
}
static int pushrB(cpu_t *c)
{
    NG_PUSH_BYTE(*regB, 5);
}
static int pushrW(cpu_t *c)
{
    NG_PUSH_WORD(*regW, 5);
}
static int pushrL(cpu_t *c)
{
    NG_PUSH_LONG(*regL, 7);
}
static int pushI(cpu_t *c)
{
    NG_PUSH_BYTE(readbyte(), 4);
}
static int pushwI(cpu_t *c)
{
    NG_PUSH_WORD(readword(), 5);
}
static int pushM00(cpu_t *c)
{
    NG_PUSH_BYTE(memB, 7);
}
static int pushwM10(cpu_t *c)
{
    NG_PUSH_WORD(memW, 7);
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// POP ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int popsr(cpu_t *c) // POP SR   00000011
{
    gen_regsSR = mem_readW(gen_regsXSP);
    gen_regsXSP+=2;
    set_cregs();
    ngp_irq_poll();
    return 6;
}

static int popF(cpu_t *c)  // POP F   00011001
{
    gen_regsSR = (gen_regsSR&0xff00) | mem_readB(gen_regsXSP);
    gen_regsXSP+=1;
    return 4;
}

static int popA(cpu_t *c)
{
    *cregsB[1] = mem_readB(gen_regsXSP);
    gen_regsXSP+=1;
    return 4;
}
static int popRW(cpu_t *c)
{
    *cregsW[opcode&7] = mem_readW(gen_regsXSP);
    gen_regsXSP+=2;
    return 4;
}
static int popRL(cpu_t *c)
{
    *cregsL[opcode&7] = mem_readL(gen_regsXSP);
    gen_regsXSP+=4;
    return 6;
}
static int poprB(cpu_t *c)
{
    *regB = mem_readB(gen_regsXSP);
    gen_regsXSP+=1;
    return 6;
}
static int poprW(cpu_t *c)
{
    *regW = mem_readW(gen_regsXSP);
    gen_regsXSP+=2;
    return 6;
}
static int poprL(cpu_t *c)
{
    *regL = mem_readL(gen_regsXSP);
    gen_regsXSP+=4;
    return 8;
}
static int popM30(cpu_t *c)
{
    mem_writeB(mem,mem_readB(gen_regsXSP));
    gen_regsXSP+=1;
    return 6;
}
static int popwM30(cpu_t *c)
{
    mem_writeW(mem,mem_readW(gen_regsXSP));
    gen_regsXSP+=2;
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// LDA ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int ldaRMW30(cpu_t *c)
{
    *cregsW[lastbyte&7] = (unsigned short)(mem&0x0000ffff);
    return 4;
}
static int ldaRML30(cpu_t *c)
{
    *cregsL[lastbyte&7] = mem;
    return 4;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// LDAR //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// EX ////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int exFF(cpu_t *c)  // EX F,F'  00010110
{
    unsigned char i = F2;

    F2 = (unsigned char)(gen_regsSR&0xff);
    gen_regsSR = (gen_regsSR&0xff00)|i;
    return 2;
}

static int exRrB(cpu_t *c) // EX R,r  11001rrr 10111RRR
{
    unsigned char i = *cregsB[lastbyte&7];
    *cregsB[lastbyte&7] = *regB;
    *regB = i;
    return 5;
}

static int exRrW(cpu_t *c) // EX R,r  11011rrr 10111RRR
{
    unsigned short i = *cregsW[lastbyte&7];
    *cregsW[lastbyte&7] = *regW;
    *regW = i;
    return 5;
}

static int exMRB00(cpu_t *c) // EX (mem),R 10000mmm 00110RRR
{
    unsigned char i = memB;
    mem_writeB(mem,*cregsB[lastbyte&7]);
    *cregsB[lastbyte&7] = i;
    return 6;
}

static int exMRW10(cpu_t *c) // EX (mem),R 10010mmm 00110RRR
{
    unsigned short i = memW;
    mem_writeW(mem,*cregsW[lastbyte&7]);
    *cregsW[lastbyte&7] = i;
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MIRR //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

const unsigned char mirrTable[256] = {  //Flavor speed hack
                                   0x00, 0x80, 0x40, 0xC0, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90, 0x50, 0xD0, 0x30, 0xB0, 0x70, 0xF0,
                                   0x08, 0x88, 0x48, 0xC8, 0x28, 0xA8, 0x68, 0xE8, 0x18, 0x98, 0x58, 0xD8, 0x38, 0xB8, 0x78, 0xF8,
                                   0x04, 0x84, 0x44, 0xC4, 0x24, 0xA4, 0x64, 0xE4, 0x14, 0x94, 0x54, 0xD4, 0x34, 0xB4, 0x74, 0xF4,
                                   0x0C, 0x8C, 0x4C, 0xCC, 0x2C, 0xAC, 0x6C, 0xEC, 0x1C, 0x9C, 0x5C, 0xDC, 0x3C, 0xBC, 0x7C, 0xFC,
                                   0x02, 0x82, 0x42, 0xC2, 0x22, 0xA2, 0x62, 0xE2, 0x12, 0x92, 0x52, 0xD2, 0x32, 0xB2, 0x72, 0xF2,
                                   0x0A, 0x8A, 0x4A, 0xCA, 0x2A, 0xAA, 0x6A, 0xEA, 0x1A, 0x9A, 0x5A, 0xDA, 0x3A, 0xBA, 0x7A, 0xFA,
                                   0x06, 0x86, 0x46, 0xC6, 0x26, 0xA6, 0x66, 0xE6, 0x16, 0x96, 0x56, 0xD6, 0x36, 0xB6, 0x76, 0xF6,
                                   0x0E, 0x8E, 0x4E, 0xCE, 0x2E, 0xAE, 0x6E, 0xEE, 0x1E, 0x9E, 0x5E, 0xDE, 0x3E, 0xBE, 0x7E, 0xFE,
                                   0x01, 0x81, 0x41, 0xC1, 0x21, 0xA1, 0x61, 0xE1, 0x11, 0x91, 0x51, 0xD1, 0x31, 0xB1, 0x71, 0xF1,
                                   0x09, 0x89, 0x49, 0xC9, 0x29, 0xA9, 0x69, 0xE9, 0x19, 0x99, 0x59, 0xD9, 0x39, 0xB9, 0x79, 0xF9,
                                   0x05, 0x85, 0x45, 0xC5, 0x25, 0xA5, 0x65, 0xE5, 0x15, 0x95, 0x55, 0xD5, 0x35, 0xB5, 0x75, 0xF5,
                                   0x0D, 0x8D, 0x4D, 0xCD, 0x2D, 0xAD, 0x6D, 0xED, 0x1D, 0x9D, 0x5D, 0xDD, 0x3D, 0xBD, 0x7D, 0xFD,
                                   0x03, 0x83, 0x43, 0xC3, 0x23, 0xA3, 0x63, 0xE3, 0x13, 0x93, 0x53, 0xD3, 0x33, 0xB3, 0x73, 0xF3,
                                   0x0B, 0x8B, 0x4B, 0xCB, 0x2B, 0xAB, 0x6B, 0xEB, 0x1B, 0x9B, 0x5B, 0xDB, 0x3B, 0xBB, 0x7B, 0xFB,
                                   0x07, 0x87, 0x47, 0xC7, 0x27, 0xA7, 0x67, 0xE7, 0x17, 0x97, 0x57, 0xD7, 0x37, 0xB7, 0x77, 0xF7,
                                   0x0F, 0x8F, 0x4F, 0xCF, 0x2F, 0xAF, 0x6F, 0xEF, 0x1F, 0x9F, 0x5F, 0xDF, 0x3F, 0xBF, 0x7F, 0xFF};

static int mirrr(cpu_t *c) // MIRR r  11011rrr 00010110
{
    unsigned short i=*regW;

    *regW=mirrTable[i&0xFF]<<8 | mirrTable[i>>8];

    return 4;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// LDxx //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int ldi(cpu_t *c)  // LDI (XDE+),(XHL+) 10000011 00010000
// LDI (XIX+),(XIY+) 10000101 00010000
{
    if (opcode&2)
    {
        // XDE/XHL
        mem_writeB((*cregsL[2])++, mem_readB((*cregsL[3])++));
    }
    else
    {
        // XIX/XIY
        mem_writeB(gen_regsXIX++, mem_readB(gen_regsXIY++));
    }
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    gen_regsSR = gen_regsSR | ((*cregsW[1]) ? VF : 0);
    return 10;
}

static int ldiw(cpu_t *c)  // LDIW (XDE+),(XHL+) 10010011 00010000
// LDIW (XIX+),(XIY+) 10010101 00010000
{
    if (opcode&2)
    {
        // XDE/XHL
        mem_writeW(*cregsL[2],mem_readW(*cregsL[3]));
        *cregsL[2]+=2;
        *cregsL[3]+=2;
    }
    else
    {
        // XIX/XIY
        mem_writeW(gen_regsXIX,mem_readW(gen_regsXIY));
        gen_regsXIX+=2;
        gen_regsXIY+=2;
        /*
        mem_writeW(*cregsL[4],mem_readW(*cregsL[5]));
        *cregsL[4]+=2;
        *cregsL[5]+=2;
        */
    }
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    gen_regsSR = gen_regsSR | ((*cregsW[1]) ? VF : 0);
    return 10;
}

static int NGP_RAMFUNC(ldir)(cpu_t *c)  // (XDE),(XHL) with opcode 10xx0011, (XIX),(XIY) with 10xx0101
{
    uint32_t *dst = opcode & 2 ? cregsL[2] : &gen_regsXIX;
    uint32_t *src = opcode & 2 ? cregsL[3] : &gen_regsXIY;
    int turn = 14 << c->shift;

    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    for (;;) {
        mem_writeB(*dst, mem_readB(*src));
        *dst += 1;
        *src += 1;
        if (!--(*cregsW[1]))        // BC
            return 10;
        if (c->icount <= turn) {    // the next item is for later
            my_pc -= 2;
            gen_regsSR |= VF;
            return 14;
        }
        c->icount -= turn;
    }
}

static int NGP_RAMFUNC(ldirw)(cpu_t *c)  // (XDE),(XHL) with opcode 10xx0011, (XIX),(XIY) with 10xx0101
{
    uint32_t *dst = opcode & 2 ? cregsL[2] : &gen_regsXIX;
    uint32_t *src = opcode & 2 ? cregsL[3] : &gen_regsXIY;
    int turn = 14 << c->shift;

    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    for (;;) {
        mem_writeW(*dst, mem_readW(*src));
        *dst += 2;
        *src += 2;
        if (!--(*cregsW[1]))        // BC
            return 10;
        if (c->icount <= turn) {    // the next item is for later
            my_pc -= 2;
            gen_regsSR |= VF;
            return 14;
        }
        c->icount -= turn;
    }
}

static int ldd(cpu_t *c)  // LDD (XDE-),(XHL-) 10000011 00010010
// LDD (XIX-),(XIY-) 10000101 00010010
{
    if (opcode&2)
    { // XDE/XHL
        mem_writeB((*cregsL[2])--,mem_readB((*cregsL[3])--));
    }
    else
    {  // XIX/XIY
        mem_writeB(gen_regsXIX--,mem_readB(gen_regsXIY--));
    }
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    gen_regsSR = gen_regsSR | ((*cregsW[1]) ? VF : 0);
    return 10;
}

static int lddw(cpu_t *c)  // LDDW (XDE-),(XHL-) 10010011 00010010
// LDDW (XIX-),(XIY-) 10010101 00010010
{
    if (opcode&2)
    { // XDE/XHL
        mem_writeW(*cregsL[2],mem_readW(*cregsL[3]));
        *cregsL[2]-= 2;
        *cregsL[3]-= 2;
    }
    else
    {  // XIX/XIY
        mem_writeW(gen_regsXIX,mem_readW(gen_regsXIY));
        gen_regsXIX-=2;
        gen_regsXIY-=2;
    }
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    gen_regsSR = gen_regsSR | ((*cregsW[1]) ? VF : 0);
    return 10;
}

static int lddr(cpu_t *c)  // (XDE),(XHL) with opcode 10xx0011, (XIX),(XIY) with 10xx0101
{
    uint32_t *dst = opcode & 2 ? cregsL[2] : &gen_regsXIX;
    uint32_t *src = opcode & 2 ? cregsL[3] : &gen_regsXIY;
    int turn = 14 << c->shift;

    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    for (;;) {
        mem_writeB(*dst, mem_readB(*src));
        *dst += -1;
        *src += -1;
        if (!--(*cregsW[1]))        // BC
            return 10;
        if (c->icount <= turn) {    // the next item is for later
            my_pc -= 2;
            gen_regsSR |= VF;
            return 14;
        }
        c->icount -= turn;
    }
}

static int lddrw(cpu_t *c)  // (XDE),(XHL) with opcode 10xx0011, (XIX),(XIY) with 10xx0101
{
    uint32_t *dst = opcode & 2 ? cregsL[2] : &gen_regsXIX;
    uint32_t *src = opcode & 2 ? cregsL[3] : &gen_regsXIY;
    int turn = 14 << c->shift;

    gen_regsSR = gen_regsSR & ~(HF|VF|NF);
    for (;;) {
        mem_writeW(*dst, mem_readW(*src));
        *dst += -2;
        *src += -2;
        if (!--(*cregsW[1]))        // BC
            return 10;
        if (c->icount <= turn) {    // the next item is for later
            my_pc -= 2;
            gen_regsSR |= VF;
            return 14;
        }
        c->icount -= turn;
    }
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// CPxx //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////
//
// H flag is always set to 0, instead of being set to 1 when a borrow from bit
//   3 to bit 4 occurs as a result of src1-src2
// just hoping this never happens :/

static int cpiB(cpu_t *c)  // CPI A,(R+)   10000RRR 00010100
{
    unsigned char i = (*cregsB[1]) - memB;

    *cregsL[opcode&7]+=1;
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 (i & SF) | ((*cregsB[1] ^ memB ^ i) & HF) |
                 ((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    return 8;
}

static int cpiW(cpu_t *c)  // CPI WA,(R+)   10010RRR 00010100
{
    unsigned short i = (*cregsW[0]) - memW;

    *cregsL[opcode&7]+= 2;
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 ((i>>8) & SF) | ((*cregsW[0] ^ memW ^ i) & HF) |
                 ((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    return 8;
}

static int cpirB(cpu_t *c) // CPIR A,(R+)   10000RRR 00010101
{
    unsigned char i = (*cregsB[1]) - memB;

    *cregsL[opcode&7]+= 1;
    *cregsW[1]-= 1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 (i & SF) | ((*cregsB[1] ^ memB ^ i) & HF) |
                 NF | ((i) ? 0 : ZF) | //((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    if ((gen_regsSR & (ZF|VF)) == VF)
    {
        my_pc-=2;
        return 14;
    }
    else
    {
        return 10;
    }
}

static int cpirW(cpu_t *c) // CPIR WA,(R+)   10010RRR 00010101
{
    unsigned short i = (*cregsW[0]) - memW;

    *cregsL[opcode&7]+=2;
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 ((i>>8) & SF) | ((*cregsW[0] ^ memW ^ i) & HF) |
                 ((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    if ((gen_regsSR & (ZF|VF)) == VF)
    {
        my_pc-=2;
        return 14;
    }
    else
    {
        return 10;
    }
}

static int cpdB(cpu_t *c)  // CPD A,(R-)   10000RRR 00010110
{
    unsigned char i = (*cregsB[1]) - memB;

    *cregsL[opcode&7]-= 1;
    *cregsW[1]-= 1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 (i & SF) | ((*cregsB[1] ^ memB ^ i) & HF) |
                 NF | ((i) ? 0 : ZF) | //((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    return 8;
}

static int cpdW(cpu_t *c)  // CPD WA,(R-)   10010RRR 00010110
{
    unsigned short i = (*cregsW[0]) - memW;

    *cregsL[opcode&7]-=2;
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 ((i>>8) & SF) | ((*cregsW[0] ^ memW ^ i) & HF) |
                 ((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    return 8;
}

static int cpdrB(cpu_t *c) // CPDR A,(R-)   10000RRR 00010111
{
    unsigned char i = (*cregsB[1]) - memB;

    *cregsL[opcode&7]-= 1;
    *cregsW[1]-= 1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 (i & SF) | ((*cregsB[1] ^ memB ^ i) & HF) |
                 NF | ((i) ? 0 : ZF) | //((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    if ((gen_regsSR & (ZF|VF)) == VF)
    {
        my_pc-=2;
        return 14;
    }
    else
    {
        return 10;
    }
}

static int cpdrW(cpu_t *c) // CPDR WA,(R-)   10010RRR 00010111
{
    unsigned short i = (*cregsW[0]) - memW;

    *cregsL[opcode&7]-=2;
    *cregsW[1]-=1; // BC
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF);
    gen_regsSR = gen_regsSR |
                 ((i>>8) & SF) | ((*cregsW[0] ^ memW ^ i) & HF) |
                 ((i) ? NF : NF|ZF) |
                 ((*cregsW[1]) ? VF : 0);
    if ((gen_regsSR & (ZF|VF)) == VF)
    {
        my_pc-=2;
        return 14;
    }
    else
    {
        return 10;
    }
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// ADD ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int addRrB(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyAddB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int addRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyAddW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int addRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyAddL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int addrIB(cpu_t *c)
{
    *regB = MyAddB(*regB,readbyte());
    return 4;
}
static int addrIW(cpu_t *c)
{
    *regW = MyAddW(*regW,readword());
    return 4;
}
static int addrIL(cpu_t *c)
{
    *regL = MyAddL(*regL,readlong());
    return 7;
}
static int addRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyAddB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int addRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyAddW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int addRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyAddL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int addMRB00(cpu_t *c)
{
    mem_writeB(mem,MyAddB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int addMRW10(cpu_t *c)
{
    mem_writeW(mem,MyAddW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int addMRL20(cpu_t *c)
{
    mem_writeL(mem,MyAddL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int addMI00(cpu_t *c)
{
    mem_writeB(mem,MyAddB(memB,readbyte()));
    return 7;
}
static int addwMI10(cpu_t *c)
{
    mem_writeW(mem,MyAddW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// ADC ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int adcRrB(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyAdcB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int adcRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyAdcW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int adcRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyAdcL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int adcrIB(cpu_t *c)
{
    *regB = MyAdcB(*regB,readbyte());
    return 4;
}
static int adcrIW(cpu_t *c)
{
    *regW = MyAdcW(*regW,readword());
    return 4;
}
static int adcrIL(cpu_t *c)
{
    *regL = MyAdcL(*regL,readlong());
    return 7;
}
static int adcRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyAdcB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int adcRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyAdcW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int adcRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyAdcL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int adcMRB00(cpu_t *c)
{
    mem_writeB(mem,MyAdcB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int adcMRW10(cpu_t *c)
{
    mem_writeW(mem,MyAdcW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int adcMRL20(cpu_t *c)
{
    mem_writeL(mem,MyAdcL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int adcMI00(cpu_t *c)
{
    mem_writeB(mem,MyAdcB(memB,readbyte()));
    return 7;
}
static int adcwMI10(cpu_t *c)
{
    mem_writeW(mem,MyAdcW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SUB ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int subRrB(cpu_t *c)
{
    *cregsB[lastbyte&7] = MySubB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int subRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MySubW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int subRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MySubL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int subrIB(cpu_t *c)
{
    *regB = MySubB(*regB,readbyte());
    return 4;
}
static int subrIW(cpu_t *c)
{
    *regW = MySubW(*regW,readword());
    return 4;
}
static int subrIL(cpu_t *c)
{
    *regL = MySubL(*regL,readlong());
    return 7;
}
static int subRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MySubB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int subRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MySubW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int subRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MySubL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int subMRB00(cpu_t *c)
{
    mem_writeB(mem,MySubB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int subMRW10(cpu_t *c)
{
    mem_writeW(mem,MySubW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int subMRL20(cpu_t *c)
{
    mem_writeL(mem,MySubL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int subMI00(cpu_t *c)
{
    mem_writeB(mem,MySubB(memB,readbyte()));
    return 7;
}
static int subwMI10(cpu_t *c)
{
    mem_writeW(mem,MySubW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SBC ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int sbcRrB(cpu_t *c)
{
    *cregsB[lastbyte&7] = MySbcB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int sbcRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MySbcW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int sbcRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MySbcL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int sbcrIB(cpu_t *c)
{
    *regB = MySbcB(*regB,readbyte());
    return 4;
}
static int sbcrIW(cpu_t *c)
{
    *regW = MySbcW(*regW,readword());
    return 4;
}
static int sbcrIL(cpu_t *c)
{
    *regL = MySbcL(*regL,readlong());
    return 7;
}
static int sbcRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MySbcB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int sbcRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MySbcW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int sbcRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MySbcL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int sbcMRB00(cpu_t *c)
{
    mem_writeB(mem,MySbcB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int sbcMRW10(cpu_t *c)
{
    mem_writeW(mem,MySbcW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int sbcMRL20(cpu_t *c)
{
    mem_writeL(mem,MySbcL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int sbcMI00(cpu_t *c)
{
    mem_writeB(mem,MySbcB(memB,readbyte()));
    return 7;
}
static int sbcwMI10(cpu_t *c)
{
    mem_writeW(mem,MySbcW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// CP ////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int cpRrB(cpu_t *c)
{
    MySubB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int cpRrW(cpu_t *c)
{
    MySubW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int cpRrL(cpu_t *c)
{
    MySubL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int cpr3B(cpu_t *c)
{
    MySubB(*regB,lastbyte&7);
    return 4;
}
static int cpr3W(cpu_t *c)
{
    MySubW(*regW,lastbyte&7);
    return 4;
}
static int cprIB(cpu_t *c)
{
    MySubB(*regB,readbyte());
    return 4;
}
static int cprIW(cpu_t *c)
{
    MySubW(*regW,readword());
    return 4;
}
static int cprIL(cpu_t *c)
{
    MySubL(*regL,readlong());
    return 7;
}
static int cpRMB00(cpu_t *c)
{
    MySubB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int cpRMW10(cpu_t *c)
{
    MySubW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int cpRML20(cpu_t *c)
{
    MySubL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int cpMRB00(cpu_t *c)
{
    MySubB(memB,*cregsB[lastbyte&7]);
    return 6;
}
static int cpMRW10(cpu_t *c)
{
    MySubW(memW,*cregsW[lastbyte&7]);
    return 6;
}
static int cpMRL20(cpu_t *c)
{
    MySubL(memL,*cregsL[lastbyte&7]);
    return 6;
}
static int cpMI00(cpu_t *c)
{
    MySubB(memB,readbyte());
    return 6;
}
static int cpwMI10(cpu_t *c)
{
    MySubW(memW,readword());
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// INC ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int inc3rB(cpu_t *c) // INC #3,r    11001rrr 01100xxx
{
    unsigned int oldC = gen_regsSR & CF;

    *regB = MyAddB(*regB,((lastbyte&7) ? (lastbyte&7) : 8));
    gen_regsSR = (gen_regsSR & ~CF) | oldC;
    return 4;
}

static int inc3rW(cpu_t *c) // INC #3,r    11011rrr 01100xxx
{
    *regW+= ((lastbyte&7) ? (lastbyte&7) : 8);
    return 4;
}

static int inc3rL(cpu_t *c) // INC #3,r    11101rrr 01100xxx
{
    *regL+= ((lastbyte&7) ? (lastbyte&7) : 8);
    return 4;
}

static int NGP_RAMFUNC(inc3M00)(cpu_t *c) // INC #3,(mem)   10000mmm 01100xxx
{
    unsigned int oldC = gen_regsSR & CF;

    mem_writeB(mem,MyAddB(memB,((lastbyte&7) ? (lastbyte&7) : 8)));
    gen_regsSR = (gen_regsSR & ~CF) | oldC;
    return 6;
}

static int incw3M10(cpu_t *c) // INCW #3,(mem)  10010mmm 01100xxx
{
    unsigned int oldC = gen_regsSR & CF;

    mem_writeW(mem,MyAddW(memW,((lastbyte&7) ? (lastbyte&7) : 8)));
    gen_regsSR = (gen_regsSR & ~CF) | oldC;
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// DEC ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int dec3rB(cpu_t *c) // DEC #3,r    11001rrr 01101xxx
{
    unsigned int oldC = gen_regsSR & CF;

    *regB = MySubB(*regB,((lastbyte&7) ? (lastbyte&7) : 8));
    gen_regsSR = (gen_regsSR & ~CF) | oldC;
    return 4;
}

static int dec3rW(cpu_t *c) // DEC #3,r    11011rrr 01101xxx
{
    *regW-= ((lastbyte&7) ? (lastbyte&7) : 8);
    return 4;
}

static int dec3rL(cpu_t *c) // DEC #3,r    11101rrr 01101xxx
{
    *regL-= ((lastbyte&7) ? (lastbyte&7) : 8);
    return 5;
}

static int dec3M00(cpu_t *c) // DEC #3,(mem)   10000mmm 01101xxx
{
    unsigned int oldC = gen_regsSR & CF;

    mem_writeB(mem,MySubB(memB,((lastbyte&7) ? (lastbyte&7) : 8)));
    gen_regsSR = (gen_regsSR & ~CF) | oldC;
    return 6;
}

static int decw3M10(cpu_t *c) // DECW #3,(mem)  10010mmm 01101xxx
{
    unsigned int oldC = gen_regsSR & CF;

    mem_writeW(mem,MySubW(memW,((lastbyte&7) ? (lastbyte&7) : 8)));
    gen_regsSR = (gen_regsSR & ~CF) | oldC;
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// NEG ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int negrB(cpu_t *c)
{
    *regB = MySubB(0,*regB);
    return 5;
}
static int negrW(cpu_t *c)
{
    *regW = MySubW(0,*regW);
    return 5;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// EXTZ //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int extzrW(cpu_t *c)
{
    *regW&=0x00ff;
    return 4;
}
static int extzrL(cpu_t *c)
{
    *regL&=0x0000ffff;
    return 4;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// EXTS //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int extsrW(cpu_t *c) // EXTS r    11011rrr 00010011
{
    if (*regW&0x80)
        *regW|=0xff00;
    else
        *regW&=0x00ff;
    return 5;
}

static int extsrL(cpu_t *c) // EXTS r    11101rrr 00010011
{
    if (*regL&0x8000)
        *regL|=0xffff0000;
    else
        *regL&=0x0000ffff;
    return 5;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// DAA ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int daar(cpu_t *c)  // DAA r    11001rrr 00010000
{
    // 100% with hardware
    unsigned char oldB = *regB;
    unsigned char addVal = 0;
    unsigned char setCy = 0;
    unsigned char i = (*regB & 0xf0);
    unsigned char j = (*regB & 0x0f);

    if (gen_regsSR & CF)
    { // C
        if (gen_regsSR & HF)
        { // H
            addVal = 0x66;
            setCy = 1;
        }
        else
        { // !H
            if      ((j<0x0a))
            {
                addVal = 0x60;
            }
            else
            {
                addVal = 0x66;
            }
            setCy = 1;
        }
    }
    else
    { // !C
        if (gen_regsSR & HF)
        { // H
            if  (oldB<0x9A)
            {
                addVal = 0x06;
            }
            else
            {
                addVal = 0x66;
            }
        }
        else
        { // !H
            if  ((i<0x90) && (j>0x09))
            {
                addVal = 0x06;
            }
            else if ((i>0x80) && (j>0x09))
            {
                addVal = 0x66;
            }
            else if ((i>0x90) && (j<0x0a))
            {
                addVal = 0x60;
            }
        }
    }
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|CF|VF);
    if (gen_regsSR & NF)
    { // adjust after SUB, SBC or NEG operation
        *regB = oldB - addVal;
        gen_regsSR = gen_regsSR | ((*regB>oldB || setCy) ? CF : 0);
    }
    else
    { // adjust after ADD or ADC operation
        *regB = oldB + addVal;
        gen_regsSR = gen_regsSR | ((*regB<oldB || setCy) ? CF : 0);
    }
    gen_regsSR = gen_regsSR |
                 (*regB & SF) |
                 ((*regB) ? 0 : ZF) |
                 (((oldB^addVal)^*regB) & HF)
                 ;
    // calculate parity
    parityB(*regB);
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// PAA ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int paarW(cpu_t *c)
{
    if (*regW&1)
        *regW+=1;
    return 4;
}
static int paarL(cpu_t *c)
{
    if (*regL&1)
        *regL+=1;
    return 4;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MUL ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int mulRrB(cpu_t *c) // MUL RR,r    11001rrr 01000RRR
{
    *cregsW[(lastbyte&7)>>1] = (*cregsB[lastbyte&7]) * (*regB);
    return 18;
}

static int mulRrW(cpu_t *c) // MUL RR,r    11011rrr 01000RRR
{
    *cregsL[lastbyte&7] = (uint32_t)(*cregsW[lastbyte&7]) * (*regW);
    return 26;
}

static int mulrIB(cpu_t *c) // MUL rr,#    11001rrr 00001000 xxxxxxxx
{
    if (opcode>=0xc8)
    {
        *cregsW[(opcode&7)>>1] = (*cregsB[opcode&7]) * readbyte();
    }
    else
    {
        *WPTR(regB) = (*regB) * readbyte();
    }
    return 18;
}

static int mulrIW(cpu_t *c) // MUL rr,#    11011rrr 00001000 xxxxxxxx xxxxxxxx
{
    *LPTR(regW) = (uint32_t)(*regW) * readword();
    return 26;
}

static int mulRMB00(cpu_t *c) // MUL RR,(mem)   10000mmm 01000RRR
{
    *cregsW[(lastbyte&7)>>1] = (*cregsB[lastbyte&7]) * memB;
    return 18;
}

static int mulRMW10(cpu_t *c) // MUL RR,(mem)   10010mmm 01000RRR
{
    *cregsL[lastbyte&7] = (uint32_t)(*cregsW[lastbyte&7]) * memW;
    return 26;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MULS //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int mulsRrB(cpu_t *c) // MULS RR,r    11001rrr 01001RRR
{
    *cregsW[(lastbyte&7)>>1] = (signed char)(*cregsB[lastbyte&7]) * (signed char)(*regB);
    return 18;
}

static int mulsRrW(cpu_t *c) // MULS RR,r    11011rrr 01001RRR
{
    *cregsL[lastbyte&7] = (signed short)(*cregsW[lastbyte&7]) * (signed short)(*regW);
    return 26;
}

static int mulsrIB(cpu_t *c) // MULS rr,#    11001rrr 00001001 xxxxxxxx
{
    if (opcode>=0xc8)
    {
        *(cregsW[(opcode&7)>>1]) = (signed char)(*cregsB[opcode&7]) * (signed char)readbyte();
    }
    else
    {
        *WPTR(regB) = (signed char)(*regB) * (signed char)readbyte();
    }
    return 18;
}

static int mulsrIW(cpu_t *c) // MULS rr,#    11011rrr 00001001 xxxxxxxx xxxxxxxx
{
    *LPTR(regW) = (signed short)(*regW) * (signed short)readword();
    return 26;
}

static int mulsRMB00(cpu_t *c) // MULS RR,(mem)  10000mmm 01001RRR
{
    *cregsW[(lastbyte&7)>>1] = (signed char)(*cregsB[lastbyte&7]) * (signed char)memB;
    return 18;
}

static int mulsRMW10(cpu_t *c) // MULS RR,(mem)  10010mmm 01001RRR
{
    *cregsL[lastbyte&7] = (signed short)(*cregsW[lastbyte&7]) * (signed short)memW;
    return 26;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// DIV ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int divRrB(cpu_t *c) // DIV RR,r    11001rrr 01010RRR
{
    *cregsW[(lastbyte&7)>>1] = myDivB(*cregsW[(lastbyte&7)>>1], *regB);
    return 22;
}

static int divRrW(cpu_t *c) // DIV RR,r    11011rrr 01010RRR
{
    *cregsL[lastbyte&7] = myDivW(*cregsL[lastbyte&7], *regW);
    return 30;
}

static int divrIB(cpu_t *c) // DIV rr,#    11001rrr 00001010 xxxxxxxx
{
    unsigned char i = readbyte();

    if (opcode>=0xc8)
    {
        *cregsW[(opcode&7)>>1] = myDivB(*cregsW[(opcode&7)>>1], i);
    }
    else
    {
        *WPTR(regB) = myDivB(*WPTR(regB), i);
    }
    return 22;
}

static int divrIW(cpu_t *c) // DIV rr,#    11011rrr 00001010 xxxxxxxx xxxxxxxx
{
    unsigned short i = readword();

    *LPTR(regW) = myDivW(*LPTR(regW), i);
    return 30;
}

static int divRMB00(cpu_t *c) // DIV RR,(mem)   10000mmm 01010RRR
{
    unsigned char i = memB;

    *cregsW[(lastbyte&7)>>1] = myDivB(*cregsW[(lastbyte&7)>>1], i);
    return 22;
}

static int divRMW10(cpu_t *c) // DIV RR,(mem)   10010mmm 01010RRR
{
    unsigned short i = memW;

    *cregsL[lastbyte&7] = myDivW(*cregsL[lastbyte&7], i);
    return 30;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// DIVS //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int divsRrB(cpu_t *c) // DIVS RR,r    11001rrr 01011RRR
{
    *cregsW[(lastbyte&7)>>1] = myDivsB((signed short)(*cregsW[(lastbyte&7)>>1]), (signed char)(*regB));
    return 24;
}

static int divsRrW(cpu_t *c) // DIVS RR,r    11011rrr 01011RRR
{
    *cregsL[lastbyte&7] = myDivsW((signed int)(*cregsL[lastbyte&7]), (signed short)(*regW));
    return 32;
}

static int divsrIB(cpu_t *c) // DIVS rr,#    11001rrr 00001011 xxxxxxxx
{
    signed char i = readbyte();

    if (opcode>=0xc8)
    {
        *cregsW[(opcode&7)>>1] = myDivsB((signed short)(*cregsW[(opcode&7)>>1]), i);
    }
    else
    {
        *WPTR(regB) = myDivsB(((int16_t)*WPTR(regB)), i);
    }
    return 24;
}

static int divsrIW(cpu_t *c) // DIVS rr,#    11011rrr 00001011 xxxxxxxx xxxxxxxx
{
    signed short i = readword();

    *LPTR(regW) = myDivsW(((int32_t)*LPTR(regW)), i);
    return 32;
}

static int divsRMB00(cpu_t *c) // DIVS RR,(mem)  10000mmm 01011RRR
{
    signed char i = memB;

    *cregsW[(lastbyte&7)>>1] = myDivsB((signed short)(*cregsW[(lastbyte&7)>>1]), i);
    return 24;
}

static int divsRMW10(cpu_t *c) // DIVS RR,(mem)  10010mmm 01011RRR
{
    signed short i = memW;

    *cregsL[lastbyte&7] = myDivsW((signed int)(*cregsL[lastbyte&7]), i);
    return 32;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MULA //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int mular(cpu_t *c) // MULA rr     11011rrr 00011001
{
    uint32_t *p;

    p = cregsL[opcode&7];
    *p+= (signed int)(((signed short)mem_readW(*cregsL[2]))*((signed short)mem_readW(*cregsL[3])));
    *cregsL[3]-=2; // XHL
    gen_regsSR = gen_regsSR & ~(SF|ZF|VF);
    gen_regsSR = gen_regsSR |
                 ((*p >> 24) & SF) |
                 ((*p) ? 0 : ZF);
    return 31;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MINC //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int minc1(cpu_t *c) // MINC1 #,r    11011rrr 00111000 xxxxxxxx xxxxxxxx
{
    unsigned short i;

    i = readword();
    *regW = (((*regW & i) == i) ? *regW - i : *regW + 1);
    return 8;
}

static int minc2(cpu_t *c) // MINC2 #,r    11011rrr 00111001 xxxxxxxx xxxxxxxx
{
    unsigned short i;

    i = readword();
    *regW = (((*regW & i) == i) ? *regW - i : *regW + 2);
    return 8;
}

static int minc4(cpu_t *c) // MINC4 #,r    11011rrr 00111010 xxxxxxxx xxxxxxxx
{
    unsigned short i;

    i = readword();
    *regW = (((*regW & i) == i) ? *regW - i : *regW + 4);
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MDEC //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int mdec1(cpu_t *c) // MDEC1 #,r    11011rrr 00111100 xxxxxxxx xxxxxxxx
{
    unsigned short i;

    i = readword();
    *regW = (((*regW & i) == i) ? *regW + i : *regW - 1);
    return 7;
}

static int mdec2(cpu_t *c) // MDEC2 #,r    11011rrr 00111101 xxxxxxxx xxxxxxxx
{
    unsigned short i;

    i = readword();
    *regW = (((*regW & i) == i) ? *regW + i : *regW - 2);
    return 7;
}

static int mdec4(cpu_t *c) // MDEC4 #,r    11011rrr 00111110 xxxxxxxx xxxxxxxx
{
    unsigned short i;

    i = readword();
    *regW = (((*regW & i) == i) ? *regW + i : *regW - 4);
    return 7;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// AND ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int NGP_RAMFUNC(andRrB)(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyAndB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int andRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyAndW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int andRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyAndL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int andrIB(cpu_t *c)
{
    *regB = MyAndB(*regB,readbyte());
    return 4;
}
static int NGP_RAMFUNC(andrIW)(cpu_t *c)
{
    *regW = MyAndW(*regW,readword());
    return 4;
}
static int andrIL(cpu_t *c)
{
    *regL = MyAndL(*regL,readlong());
    return 7;
}
static int andRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyAndB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int andRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyAndW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int andRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyAndL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int andMRB00(cpu_t *c)
{
    mem_writeB(mem,MyAndB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int andMRW10(cpu_t *c)
{
    mem_writeW(mem,MyAndW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int andMRL20(cpu_t *c)
{
    mem_writeL(mem,MyAndL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int andMI00(cpu_t *c)
{
    mem_writeB(mem,MyAndB(memB,readbyte()));
    return 7;
}
static int andwMI10(cpu_t *c)
{
    mem_writeW(mem,MyAndW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// OR ////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int orRrB(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyOrB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int orRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyOrW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int orRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyOrL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int orrIB(cpu_t *c)
{
    *regB = MyOrB(*regB,readbyte());
    return 4;
}
static int orrIW(cpu_t *c)
{
    *regW = MyOrW(*regW,readword());
    return 4;
}
static int orrIL(cpu_t *c)
{
    *regL = MyOrL(*regL,readlong());
    return 7;
}
static int orRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyOrB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int orRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyOrW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int orRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyOrL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int orMRB00(cpu_t *c)
{
    mem_writeB(mem,MyOrB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int orMRW10(cpu_t *c)
{
    mem_writeW(mem,MyOrW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int orMRL20(cpu_t *c)
{
    mem_writeL(mem,MyOrL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int orMI00(cpu_t *c)
{
    mem_writeB(mem,MyOrB(memB,readbyte()));
    return 7;
}
static int orwMI10(cpu_t *c)
{
    mem_writeW(mem,MyOrW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// XOR ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int xorRrB(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyXorB(*cregsB[lastbyte&7],*regB);
    return 4;
}
static int xorRrW(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyXorW(*cregsW[lastbyte&7],*regW);
    return 4;
}
static int xorRrL(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyXorL(*cregsL[lastbyte&7],*regL);
    return 7;
}
static int xorrIB(cpu_t *c)
{
    *regB = MyXorB(*regB,readbyte());
    return 4;
}
static int xorrIW(cpu_t *c)
{
    *regW = MyXorW(*regW,readword());
    return 4;
}
static int xorrIL(cpu_t *c)
{
    *regL = MyXorL(*regL,readlong());
    return 7;
}
static int xorRMB00(cpu_t *c)
{
    *cregsB[lastbyte&7] = MyXorB(*cregsB[lastbyte&7],memB);
    return 4;
}
static int xorRMW10(cpu_t *c)
{
    *cregsW[lastbyte&7] = MyXorW(*cregsW[lastbyte&7],memW);
    return 4;
}
static int xorRML20(cpu_t *c)
{
    *cregsL[lastbyte&7] = MyXorL(*cregsL[lastbyte&7],memL);
    return 6;
}
static int xorMRB00(cpu_t *c)
{
    mem_writeB(mem,MyXorB(memB,*cregsB[lastbyte&7]));
    return 6;
}
static int xorMRW10(cpu_t *c)
{
    mem_writeW(mem,MyXorW(memW,*cregsW[lastbyte&7]));
    return 6;
}
static int xorMRL20(cpu_t *c)
{
    mem_writeL(mem,MyXorL(memL,*cregsL[lastbyte&7]));
    return 10;
}
static int xorMI00(cpu_t *c)
{
    mem_writeB(mem,MyXorB(memB,readbyte()));
    return 7;
}
static int xorwMI10(cpu_t *c)
{
    mem_writeW(mem,MyXorW(memW,readword()));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// CPL ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int cplrB(cpu_t *c)
{
    *regB = ~*regB;
    gen_regsSR|= HF|NF;
    return 4;
}
static int cplrW(cpu_t *c)
{
    *regW = ~*regW;
    gen_regsSR|= HF|NF;
    return 4;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// LDCF //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define BITN(n) (1u << ((n) & 15))

#define LDCF(A,B) if (A & BITN(B)) gen_regsSR|= CF; \
    else    gen_regsSR&= ~CF;

static int ldcf4rB(cpu_t *c)
{
    LDCF(*regB,(readbyte() & 15));
    return 4;
}
static int ldcf4rW(cpu_t *c)
{
    LDCF(*regW,(readbyte() & 15));
    return 4;
}
static int ldcfArB(cpu_t *c)
{
    LDCF(*regB,(*cregsB[1] & 15));
    return 4;
}
static int ldcfArW(cpu_t *c)
{
    LDCF(*regW,(*cregsB[1] & 15));
    return 4;
}
static int ldcf3M30(cpu_t *c)
{
    LDCF(mem_readB(mem),lastbyte&7);
    return 8;
}
static int ldcfAM30(cpu_t *c)
{
    LDCF(mem_readB(mem),(*cregsB[1] & 7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// STCF //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int stcf4rB(cpu_t *c) // STCF #4,r   11001rrr 00100100 0000xxxx
{
    if (gen_regsSR & CF)
        *regB|= BITN((readbyte() & 15));
    else
        *regB&= ~BITN((readbyte() & 15));
    return 4;
}

static int stcf4rW(cpu_t *c) // STCF #4,r   11011rrr 00100100 0000xxxx
{
    if (gen_regsSR & CF)
        *regW|= BITN((readbyte() & 15));
    else
        *regW&= ~BITN((readbyte() & 15));
    return 4;
}

static int stcfArB(cpu_t *c) // STCF A,r    11001rrr 00101100
{
    if (gen_regsSR & CF)
        *regB|= BITN((*cregsB[1] & 15));
    else
        *regB&= ~BITN((*cregsB[1] & 15));
    return 4;
}

static int stcfArW(cpu_t *c) // STCF A,r    11011rrr 00101100
{
    if (gen_regsSR & CF)
        *regW|= BITN((*cregsB[1] & 15));
    else
        *regW&= ~BITN((*cregsB[1] & 15));
    return 4;
}

static int stcf3M30(cpu_t *c) // STCF #3,(mem)  10110mmm 10100xxx
{
    if (gen_regsSR & CF)
        mem_writeB(mem,mem_readB(mem) | BITN(lastbyte&7));
    else
        mem_writeB(mem,mem_readB(mem) & ~BITN(lastbyte&7));
    return 8;
}

static int stcfAM30(cpu_t *c) // STCF A,(mem)   10110mmm 00101100
{
    if (gen_regsSR & CF)
        mem_writeB(mem,mem_readB(mem) | BITN((*cregsB[1] & 7)));
    else
        mem_writeB(mem,mem_readB(mem) & ~BITN((*cregsB[1] & 7)));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// ANDCF /////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define ANDCF(A,B) if ((A & BITN(B)) && (gen_regsSR & CF)) gen_regsSR|= CF; \
    else          gen_regsSR&= ~CF;

static int andcf4rB(cpu_t *c)
{
    ANDCF(*regB, (readbyte() & 15));
    return 4;
}
static int andcf4rW(cpu_t *c)
{
    ANDCF(*regW, (readbyte() & 15));
    return 4;
}
static int andcfArB(cpu_t *c)
{
    ANDCF(*regB, (*cregsB[1] & 15));
    return 4;
}
static int andcfArW(cpu_t *c)
{
    ANDCF(*regW, (*cregsB[1] & 15));
    return 4;
}
static int andcf3M30(cpu_t *c)
{
    ANDCF(mem_readB(mem), lastbyte&7);
    return 8;
}
static int andcfAM30(cpu_t *c)
{
    ANDCF(mem_readB(mem), (*cregsB[1] & 7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// ORCF //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define ORCF(A,B) gen_regsSR|= ((A >> B) & CF);

static int orcf4rB(cpu_t *c)
{
    ORCF(*regB, (readbyte() & 15));
    return 4;
}
static int orcf4rW(cpu_t *c)
{
    ORCF(*regW, (readbyte() & 15));
    return 4;
}
static int orcfArB(cpu_t *c)
{
    ORCF(*regB, (*cregsB[1] & 15));
    return 4;
}
static int orcfArW(cpu_t *c)
{
    ORCF(*regW, (*cregsB[1] & 15));
    return 4;
}
static int orcf3M30(cpu_t *c)
{
    ORCF(mem_readB(mem), (lastbyte&7));
    return 8;
}
static int orcfAM30(cpu_t *c)
{
    ORCF(mem_readB(mem), (*cregsB[1] & 7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// XORCF /////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define XORCF(A,B) gen_regsSR^= ((A >> B) & CF);

static int xorcf4rB(cpu_t *c)
{
    XORCF(*regB, (readbyte() & 15));
    return 4;
}
static int xorcf4rW(cpu_t *c)
{
    XORCF(*regW, (readbyte() & 15));
    return 4;
}
static int xorcfArB(cpu_t *c)
{
    XORCF(*regB, (*cregsB[1] & 15));
    return 4;
}
static int xorcfArW(cpu_t *c)
{
    XORCF(*regW, (*cregsB[1] & 15));
    return 4;
}
static int xorcf3M30(cpu_t *c)
{
    XORCF(mem_readB(mem), (lastbyte&7));
    return 8;
}
static int xorcfAM30(cpu_t *c)
{
    XORCF(mem_readB(mem), (*cregsB[1] & 7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// xCF ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int rcf(cpu_t *c)
{
    gen_regsSR&= ~(HF|NF|CF);
    return 2;
}
static int scf(cpu_t *c)
{
    gen_regsSR = (gen_regsSR & ~(HF|NF)) | CF;
    return 2;
}
static int ccf(cpu_t *c)
{
    gen_regsSR = (gen_regsSR & ~NF) ^ CF;
    return 2;
}
static int zcf(cpu_t *c)
{
    gen_regsSR = (gen_regsSR & ~(NF|CF)) | ((gen_regsSR & ZF) ? 0 : CF);
    return 2;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// BIT ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

#define BIT(A,B) gen_regsSR = (gen_regsSR & ~(ZF|NF)) | ((A & BITN(B)) ? HF : HF|ZF);

static int bit4rB(cpu_t *c)
{
    BIT(*regB, readbyte());
    return 4;
}
static int bit4rW(cpu_t *c)
{
    BIT(*regW, readbyte());
    return 4;
}
static int NGP_RAMFUNC(bit3M30)(cpu_t *c)
{
    BIT(mem_readB(mem), lastbyte&7);
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RES ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int res4rB(cpu_t *c)
{
    *regB&= ~BITN(readbyte());
    return 4;
}
static int res4rW(cpu_t *c)
{
    *regW&= ~BITN(readbyte());
    return 4;
}
static int res3M30(cpu_t *c)
{
    mem_writeB(mem,mem_readB(mem) & ~BITN(lastbyte&7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SET ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int set4rB(cpu_t *c)
{
    *regB|= BITN(readbyte());
    return 4;
}
static int set4rW(cpu_t *c)
{
    *regW|= BITN(readbyte());
    return 4;
}

//Flavor
static int set3M30(cpu_t *c)
{
    mem_writeB(mem,  mem_readB(mem) | BITN(lastbyte&7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// CHG ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int chg4rB(cpu_t *c)
{
    *regB^= BITN(readbyte());
    return 4;
}
static int chg4rW(cpu_t *c)
{
    *regW^= BITN(readbyte());
    return 4;
}
static int chg3M30(cpu_t *c)
{
    mem_writeB(mem,mem_readB(mem) ^ BITN(lastbyte&7));
    return 8;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// TSET //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int tset4rB(cpu_t *c) // TSET #4,r   11001rrr 00110100 0000xxxx
{
    unsigned char i = readbyte();

    gen_regsSR = gen_regsSR & ~(ZF|NF);
    gen_regsSR = gen_regsSR |
                 ((*regB&BITN(i)) ? HF : HF|ZF);
    *regB |= BITN(i);
    return 6;
}

static int tset4rW(cpu_t *c) // TSET #4,r   11011rrr 00110100 0000xxxx
{
    unsigned char i = readbyte();

    gen_regsSR = gen_regsSR & ~(ZF|NF);
    gen_regsSR = gen_regsSR |
                 ((*regW&BITN(i)) ? HF : HF|ZF);
    *regW |= BITN(i);
    return 6;
}

static int tset3M30(cpu_t *c) // TSET #3,(mem)  10110mmm 10101xxx
{
    unsigned char i = mem_readB(mem);

    gen_regsSR = gen_regsSR & ~(ZF|NF);
    gen_regsSR = gen_regsSR |
                 ((i&BITN(lastbyte&7)) ? HF : HF|ZF);
    mem_writeB(mem,i | BITN(lastbyte&7));
    return 10;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// BS1 ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int bs1b(cpu_t *c) // BS1B A,r     11011rrr 00001111
{
   unsigned char ret;
   unsigned short i = *regW;

   if (i==0)
   {
      gen_regsSR |= VF;
      return 4;
   }

   ret         = 15;

   gen_regsSR &= ~VF;

   while (i<0x8000)
   {
      i = i<<1;
      ret -= 1;
   }

   *cregsB[1] = ret;
   return 4;
}

static int bs1f(cpu_t *c) // BS1F A,r     11011rrr 00001110
{
   unsigned char ret = 0;
   unsigned short i = *regW;

   if (i==0)
   {
      gen_regsSR|= VF;
      return 4;
   }

   gen_regsSR&= ~VF;

   while (!(i&1))
   {
      i = i>>1;
      ret+=1;
   }

   *cregsB[1] = ret;

   return 4;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// MISC //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int nop(cpu_t *c)
{
    return 1;
}
static int normal(cpu_t *c) // not on the 900/H
{
    return 4;
}
static int tmax(cpu_t *c) // always in MAX mode
{
    return 4;
}
static int ei(cpu_t *c)
{
    gen_regsSR = (gen_regsSR & 0x8fff) | ((readbyte() & 7)<<12);
    ngp_irq_poll();
    return 5;
}

static int swi(cpu_t *c) // SWI #3     11111xxx
{
    ngp_soft_int(c, opcode & 7);
    return 16;
}

static int halt(cpu_t *c)
{
    // wait here until an interrupt is taken
    --my_pc;
    c->halted = 1;
    if (c->icount > 0)
        c->icount = 0;
    return 0;
}

//link y unlink joden el rockman

static int link(cpu_t *c) // LINK r,d16    11101rrr 00001100 xxxxxxxx xxxxxxxx
{
    mem_writeL(gen_regsXSP-=4,*regL);
    *regL = gen_regsXSP;
    gen_regsXSP+= (signed short)readword();
    return 10;
}

static int unlk(cpu_t *c) // UNLK r     11101rrr 00001101
{
    gen_regsXSP = *regL;
    *regL = mem_readL(gen_regsXSP);
    gen_regsXSP+=4;
    return 8;
}

static int ldf(cpu_t *c) // LDF #3     00010111 00000xxx
{
    gen_regsSR = (gen_regsSR & 0xf8ff) | ((readbyte() & 3) << 8);
    set_cregs();
    return 2;
}

static int incf(cpu_t *c) // INCF      00001100
{
    unsigned int i = gen_regsSR & 0x0700;

    i = (i + 0x0100) & 0x0700;
    i = i & 0x0300;
    gen_regsSR = (gen_regsSR & 0xf8ff) | i;
    set_cregs();
    return 2;
}

static int decf(cpu_t *c) // DECF      00001101
{
    unsigned int i = gen_regsSR & 0x0700;

    i = (i - 0x0100) & 0x0700;
    i = i & 0x0300;
    gen_regsSR = (gen_regsSR & 0xf8ff) | i;
    set_cregs();
    return 2;
}

static int sccB0(cpu_t *c)
{
    *regB = valCond0();
    return 6;
}
static int sccB1(cpu_t *c)
{
    *regB = valCond1();
    return 6;
}
static int sccB2(cpu_t *c)
{
    *regB = valCond2();
    return 6;
}
static int sccB3(cpu_t *c)
{
    *regB = valCond3();
    return 6;
}
static int sccB4(cpu_t *c)
{
    *regB = valCond4();
    return 6;
}
static int sccB5(cpu_t *c)
{
    *regB = valCond5();
    return 6;
}
static int sccB6(cpu_t *c)
{
    *regB = valCond6();
    return 6;
}
static int sccB7(cpu_t *c)
{
    *regB = valCond7();
    return 6;
}
static int sccB8(cpu_t *c)
{
    *regB = valCond8();
    return 6;
}
static int sccB9(cpu_t *c)
{
    *regB = valCond9();
    return 6;
}
static int sccBA(cpu_t *c)
{
    *regB = valCondA();
    return 6;
}
static int sccBB(cpu_t *c)
{
    *regB = valCondB();
    return 6;
}
static int sccBC(cpu_t *c)
{
    *regB = valCondC();
    return 6;
}
static int sccBD(cpu_t *c)
{
    *regB = valCondD();
    return 6;
}
static int sccBE(cpu_t *c)
{
    *regB = valCondE();
    return 6;
}
static int sccBF(cpu_t *c)
{
    *regB = valCondF();
    return 6;
}

static int sccW0(cpu_t *c)
{
    *regW = valCond0();
    return 6;
}
static int sccW1(cpu_t *c)
{
    *regW = valCond1();
    return 6;
}
static int sccW2(cpu_t *c)
{
    *regW = valCond2();
    return 6;
}
static int sccW3(cpu_t *c)
{
    *regW = valCond3();
    return 6;
}
static int sccW4(cpu_t *c)
{
    *regW = valCond4();
    return 6;
}
static int sccW5(cpu_t *c)
{
    *regW = valCond5();
    return 6;
}
static int sccW6(cpu_t *c)
{
    *regW = valCond6();
    return 6;
}
static int sccW7(cpu_t *c)
{
    *regW = valCond7();
    return 6;
}
static int sccW8(cpu_t *c)
{
    *regW = valCond8();
    return 6;
}
static int sccW9(cpu_t *c)
{
    *regW = valCond9();
    return 6;
}
static int sccWA(cpu_t *c)
{
    *regW = valCondA();
    return 6;
}
static int sccWB(cpu_t *c)
{
    *regW = valCondB();
    return 6;
}
static int sccWC(cpu_t *c)
{
    *regW = valCondC();
    return 6;
}
static int sccWD(cpu_t *c)
{
    *regW = valCondD();
    return 6;
}
static int sccWE(cpu_t *c)
{
    *regW = valCondE();
    return 6;
}
static int sccWF(cpu_t *c)
{
    *regW = valCondF();
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// LDC/X /////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int ldccrB(cpu_t *c)
{
    ((uint8_t *)c->cr)[readbyte() & 63] = *regB;
    return 8;
}
static int ldccrW(cpu_t *c)
{
    *(uint16_t *)(void *)((uint8_t *)c->cr + (readbyte() & 62)) = *regW;
    return 8;
}
static int ldccrL(cpu_t *c)
{
    c->cr[(readbyte() & 63) >> 2] = *regL;
    return 8;
}
static int ldcrcB(cpu_t *c)
{
    *regB = ((uint8_t *)c->cr)[readbyte() & 63];
    return 8;
}
static int ldcrcW(cpu_t *c)
{
    *regW = *(uint16_t *)(void *)((uint8_t *)c->cr + (readbyte() & 62));
    return 8;
}
static int ldcrcL(cpu_t *c)
{
    *regL = c->cr[(readbyte() & 63) >> 2];
    return 8;
}
static int ldx(cpu_t *c)  // LDX (#8),#   11110111 00000000 xxxxxxxx 00000000 xxxxxxxx 00000000
{
    unsigned char num8, data;
    readbyte();
    num8 = readbyte();
    readbyte();
    data = readbyte();
    readbyte();
    mem_writeB(num8,data);
    return 9;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RLC ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int rlc4rB(cpu_t *c)
{
    *regB = MyRlcB(*regB,readbyte());
    return 6;
}
static int rlc4rW(cpu_t *c)
{
    *regW = MyRlcW(*regW,readbyte());
    return 6;
}
static int rlc4rL(cpu_t *c)
{
    *regL = MyRlcL(*regL,readbyte());
    return 8;
}
static int rlcArB(cpu_t *c)
{
    *regB = MyRlcB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int rlcArW(cpu_t *c)
{
    *regW = MyRlcW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int rlcArL(cpu_t *c)
{
    *regL = MyRlcL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int rlcM00(cpu_t *c)
{
    mem_writeB(mem,MyRlcB(memB,1));
    return 6;
}
static int rlcwM10(cpu_t *c)
{
    mem_writeW(mem,MyRlcW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RRC ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int rrc4rB(cpu_t *c)
{
    *regB = MyRrcB(*regB,readbyte());
    return 6;
}
static int rrc4rW(cpu_t *c)
{
    *regW = MyRrcW(*regW,readbyte());
    return 6;
}
static int rrc4rL(cpu_t *c)
{
    *regL = MyRrcL(*regL,readbyte());
    return 8;
}
static int rrcArB(cpu_t *c)
{
    *regB = MyRrcB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int rrcArW(cpu_t *c)
{
    *regW = MyRrcW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int rrcArL(cpu_t *c)
{
    *regL = MyRrcL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int rrcM00(cpu_t *c)
{
    mem_writeB(mem,MyRrcB(memB,1));
    return 6;
}
static int rrcwM10(cpu_t *c)
{
    mem_writeW(mem,MyRrcW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RL ////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int rl4rB(cpu_t *c)
{
    *regB = MyRlB(*regB,readbyte());
    return 6;
}
static int rl4rW(cpu_t *c)
{
    *regW = MyRlW(*regW,readbyte());
    return 6;
}
static int rl4rL(cpu_t *c)
{
    *regL = MyRlL(*regL,readbyte());
    return 8;
}
static int rlArB(cpu_t *c)
{
    *regB = MyRlB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int rlArW(cpu_t *c)
{
    *regW = MyRlW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int rlArL(cpu_t *c)
{
    *regL = MyRlL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int rlM00(cpu_t *c)
{
    mem_writeB(mem,MyRlB(memB,1));
    return 6;
}
static int rlwM10(cpu_t *c)
{
    mem_writeW(mem,MyRlW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RR ////////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int rr4rB(cpu_t *c)
{
    *regB = MyRrB(*regB,readbyte());
    return 6;
}
static int rr4rW(cpu_t *c)
{
    *regW = MyRrW(*regW,readbyte());
    return 6;
}
static int rr4rL(cpu_t *c)
{
    *regL = MyRrL(*regL,readbyte());
    return 8;
}
static int rrArB(cpu_t *c)
{
    *regB = MyRrB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int rrArW(cpu_t *c)
{
    *regW = MyRrW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int rrArL(cpu_t *c)
{
    *regL = MyRrL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int rrM00(cpu_t *c)
{
    mem_writeB(mem,MyRrB(memB,1));
    return 6;
}
static int rrwM10(cpu_t *c)
{
    mem_writeW(mem,MyRrW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SLA ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int sla4rB(cpu_t *c)
{
    *regB = MySlaB(*regB,readbyte());
    return 6;
}
static int sla4rW(cpu_t *c)
{
    *regW = MySlaW(*regW,readbyte());
    return 6;
}
static int sla4rL(cpu_t *c)
{
    *regL = MySlaL(*regL,readbyte());
    return 8;
}
static int slaArB(cpu_t *c)
{
    *regB = MySlaB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int slaArW(cpu_t *c)
{
    *regW = MySlaW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int slaArL(cpu_t *c)
{
    *regL = MySlaL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int slaM00(cpu_t *c)
{
    mem_writeB(mem,MySlaB(memB,1));
    return 6;
}
static int slawM10(cpu_t *c)
{
    mem_writeW(mem,MySlaW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SRA ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int sra4rB(cpu_t *c)
{
    *regB = MySraB(*regB,readbyte());
    return 6;
}
static int sra4rW(cpu_t *c)
{
    *regW = MySraW(*regW,readbyte());
    return 6;
}
static int sra4rL(cpu_t *c)
{
    *regL = MySraL(*regL,readbyte());
    return 8;
}
static int sraArB(cpu_t *c)
{
    *regB = MySraB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int sraArW(cpu_t *c)
{
    *regW = MySraW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int sraArL(cpu_t *c)
{
    *regL = MySraL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int sraM00(cpu_t *c)
{
    mem_writeB(mem,MySraB(memB,1));
    return 6;
}
static int srawM10(cpu_t *c)
{
    mem_writeW(mem,MySraW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SLL ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int sll4rB(cpu_t *c)
{
    *regB = MySlaB(*regB,readbyte());
    return 6;
}
static int sll4rW(cpu_t *c)
{
    *regW = MySlaW(*regW,readbyte());
    return 6;
}
static int sll4rL(cpu_t *c)
{
    *regL = MySlaL(*regL,readbyte());
    return 8;
}
static int sllArB(cpu_t *c)
{
    *regB = MySlaB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int sllArW(cpu_t *c)
{
    *regW = MySlaW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int sllArL(cpu_t *c)
{
    *regL = MySlaL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int sllM00(cpu_t *c)
{
    mem_writeB(mem,MySlaB(memB,1));
    return 6;
}
static int sllwM10(cpu_t *c)
{
    mem_writeW(mem,MySlaW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// SRL ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int srl4rB(cpu_t *c)
{
    *regB = MySrlB(*regB,readbyte());
    return 6;
}
static int srl4rW(cpu_t *c)
{
    *regW = MySrlW(*regW,readbyte());
    return 6;
}
static int srl4rL(cpu_t *c)
{
    *regL = MySrlL(*regL,readbyte());
    return 8;
}
static int srlArB(cpu_t *c)
{
    *regB = MySrlB(*regB,*cregsB[1] & 0x0F);
    return 6;
}
static int srlArW(cpu_t *c)
{
    *regW = MySrlW(*regW,*cregsB[1] & 0x0F);
    return 6;
}
static int srlArL(cpu_t *c)
{
    *regL = MySrlL(*regL,*cregsB[1] & 0x0F);
    return 8;
}
static int srlM00(cpu_t *c)
{
    mem_writeB(mem,MySrlB(memB,1));
    return 6;
}
static int srlwM10(cpu_t *c)
{
    mem_writeW(mem,MySrlW(memW,1));
    return 6;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RxD ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int rld00(cpu_t *c) // RLD A,(mem)   10000mmm 00000110
{
    unsigned char i,j;

    i = memB;
    j = (*cregsB[1])&0x0f;
    *cregsB[1] = ((*cregsB[1])&0xf0)|((i&0xf0)>>4);
    mem_writeB(mem,((i&0x0f)<<4)|j);
    // update flags
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF|NF);
    gen_regsSR = gen_regsSR |
                 (*cregsB[1] & SF) |
                 ((*cregsB[1]) ? 0 : ZF) |
                 evenbits(*cregsB[1]);

   return 12;
}

static int rrd00(cpu_t *c) // RRD A,(mem)   10000mmm 00000111
{
    unsigned char i,j;

    i = memB;
    j = (*cregsB[1])&0x0f;
    *cregsB[1] = ((*cregsB[1])&0xf0)|(i&0x0f);
    mem_writeB(mem,((i>>4)|(j<<4)));
    // update flags
    gen_regsSR = gen_regsSR & ~(SF|ZF|HF|VF|NF);
    gen_regsSR = gen_regsSR |
                 (*cregsB[1] & SF) |
                 ((*cregsB[1]) ? 0 : ZF) |
                 evenbits(*cregsB[1]);
    return 12;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// JP/JR /////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int jp16(cpu_t *c)  // JP #16    00011010 xxxxxxxx xxxxxxxx
{
    doJumpTo(readword());
    return 7;
}

static int jp24(cpu_t *c)  // JP #24    00011011 xxxxxxxx xxxxxxxx xxxxxxxx
{
    doJumpTo(read24());
    return 7;
}

static int jrcc0(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    skipJumpByte();
    return 4;
}

static int jrcc1(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond1())
    {
        doJumpByte();
        return 8;
    }

    skipJumpByte();
    return 4;
}

static int jrcc2(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond2())
    {
        doJumpByte();
        return 8;
    }

    skipJumpByte();
    return 4;
}

static int jrcc3(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond3())
    {
        doJumpByte();
        return 8;
    }

    skipJumpByte();
    return 4;
}

static int jrcc4(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond4())
    {
        doJumpByte();
        return 8;
    }

    skipJumpByte();
    return 4;
}

static int jrcc5(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond5())
    {
        doJumpByte();
        return 8;
    }

    skipJumpByte();
    return 4;
}

static int NGP_RAMFUNC(jrcc6)(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond6())
    {
        doJumpByte();
        return 8;
    }
    skipJumpByte();
    return 4;
}

static int jrcc7(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (cond7())
    {
        doJumpByte();
        return 8;
    }

    skipJumpByte();
    return 4;
}

static int jrcc8(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
        doJumpByte();
        return 8;

}

static int jrcc9(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if(notCond9())
    {
        skipJumpByte();
        return 4;
    }

    doJumpByte();
    return 8;
}

static int jrccA(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if(notCondA())
    {
        skipJumpByte();
        return 4;
    }

    doJumpByte();
    return 8;
}

static int jrccB(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if(notCondB())
    {
        skipJumpByte();
        return 4;
    }

    doJumpByte();
    return 8;
}

static int jrccC(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if(notCondC())
    {
        skipJumpByte();
        return 4;
    }

    doJumpByte();
    return 8;
}

static int jrccD(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if(notCondD())
    {
        skipJumpByte();
        return 4;
    }

    doJumpByte();
    return 8;
}

static int jrccE(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if (notCondE())
    {
        // no need to read
        skipJumpByte();
        return 4;
    }
    doJumpByte();
    return 8;
}

static int jrccF(cpu_t *c)  // JR cc,$+2+d8   0110cccc xxxxxxxx
{
    if(notCondF())
    {
        skipJumpByte();
        return 4;
    }

    doJumpByte();
    return 8;
}

static int jrlcc0(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    skipJumpWord();
    return 4;
}

static int jrlcc1(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond1())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc2(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond2())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc3(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond3())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc4(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond4())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc5(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond5())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc6(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond6())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc7(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (cond7())
    {
        doJumpWord();
        return 8;
    }

    skipJumpWord();
    return 4;
}

static int jrlcc8(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
        doJumpWord();
        return 8;

}

static int jrlcc9(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (notCond9())
    {
        skipJumpWord();
        return 4;
    }

    doJumpWord();
    return 8;
}

static int jrlccA(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (notCondA())
    {
        skipJumpWord();
        return 4;
    }

    doJumpWord();
    return 8;
}

static int jrlccB(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (notCondB())
    {
        skipJumpWord();
        return 4;
    }

    doJumpWord();
    return 8;
}

static int jrlccC(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (notCondC())
    {
        skipJumpWord();
        return 4;
    }

    doJumpWord();
    return 8;
}

static int jrlccD(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (notCondD())
    {
        skipJumpWord();
        return 4;
    }

    doJumpWord();
    return 8;
}

static int jrlccE(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    //Thor
    if (notCondE())
    {
        skipJumpWord();
        return 4;
    }
    doJumpWord();
    return 8;
}

static int jrlccF(cpu_t *c)  // JR cc,$+2+d16   0110cccc xxxxxxxx
{
    if (notCondF())
    {
        skipJumpWord();
        return 4;
    }

    doJumpWord();
    return 8;
}

/* JP cc,mem */
static int jpccM300(cpu_t *c) { return 4; }

static int jpccM301(cpu_t *c) // JP cc,mem
{
    if (cond1())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM302(cpu_t *c) // JP cc,mem
{
    if (cond2())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM303(cpu_t *c) // JP cc,mem
{
    if (cond3())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM304(cpu_t *c) // JP cc,mem
{
    if (cond4())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM305(cpu_t *c) // JP cc,mem
{
    if (cond5())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM306(cpu_t *c) // JP cc,mem
{
    if (gen_regsSR & ZF)//cond6())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM307(cpu_t *c) // JP cc,mem
{
    if (gen_regsSR & CF)//cond7())
    {
        doJumpTo(mem);
        return 9;
    }
    else
        return 6;
}

static int jpccM308(cpu_t *c) // JP cc,mem
{
        doJumpTo(mem);
        return 9;
    //else
}

static int jpccM309(cpu_t *c) // JP cc,mem
{
    if (notCond9())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

static int jpccM30A(cpu_t *c) // JP cc,mem
{
    if (notCondA())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

static int jpccM30B(cpu_t *c) // JP cc,mem
{
    if (notCondB())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

static int jpccM30C(cpu_t *c) // JP cc,mem
{
    if (notCondC())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

static int jpccM30D(cpu_t *c) // JP cc,mem
{
    if (notCondD())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

static int jpccM30E(cpu_t *c) // JP cc,mem
{
    if (notCondE())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

static int jpccM30F(cpu_t *c) // JP cc,mem
{
    if (notCondF())
    {
        return 6;
    }

    doJumpTo(mem);
    return 9;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// CALL //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int call16(cpu_t *c) // CALL #16    00011100 xxxxxxxx xxxxxxxx
{
    unsigned int address = readword();

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(address);
    return 12;
}

static int call24(cpu_t *c) // CALL #24    00011101 xxxxxxxx xxxxxxxx xxxxxxxx
{
    unsigned int address = read24();

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(address);
    return 12;
}

static int NGP_RAMFUNC(calr)(cpu_t *c)  // CALR $+3+d16   00011110 xxxxxxxx xxxxxxxx
{
    signed short d16 = readword();

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    my_pc+= d16;
    return 12;
}

/* CALL cc,mem  10110mmm 1110cccc */
static int callccM300(cpu_t *c) { return 6; }

static int callccM301(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (cond1())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM302(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (cond2())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM303(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (cond3())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM304(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (cond4())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM305(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (cond5())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM306(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (gen_regsSR & ZF)//cond6())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM307(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (gen_regsSR & CF)//cond7())
    {
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    }
    else
        return 6;
}

static int callccM308(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
        mem_writeL(gen_regsXSP-=4,gen_regsPC);
        SETPC(mem);
        return 12;
    //else
}

static int callccM309(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCond9())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

static int callccM30A(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCondA())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

static int callccM30B(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCondB())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

static int callccM30C(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCondC())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

static int callccM30D(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCondD())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

static int callccM30E(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCondE())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

static int callccM30F(cpu_t *c) // CALL cc,mem  10110mmm 1110cccc
{
    if (notCondF())
        return 6;

    mem_writeL(gen_regsXSP-=4,gen_regsPC);
    SETPC(mem);
    return 12;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// DJNZ //////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int djnzB(cpu_t *c) // DJNZ r,$+3+d8  11001rrr 00011100 xxxxxxxx
{
    if (--*regB)
    {
        signed char d8 = readbyte();
        my_pc+= d8;
        return 11;
    }
    else
    {
        ++my_pc;
        return 7;
    }
}

static int djnzW(cpu_t *c) // DJNZ r,$+3+d8  11011rrr 00011100 xxxxxxxx
{
    if (--*regW)
    {
        signed char d8 = readbyte();
        my_pc+= d8;
        return 11;
    }
    else
    {
        ++my_pc;
        return 7;
    }
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// RET ///////////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int ret(cpu_t *c)  // RET     00001110
{
    SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
    return 9;
}

/* RET cc    10110000 1111cccc */
static int retcc0(cpu_t *c) { return 6; }

static int retcc1(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (cond1())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retcc2(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (cond2())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retcc3(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (cond3())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retcc4(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (cond4())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retcc5(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (cond5())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retcc6(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (gen_regsSR & ZF)//cond6())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retcc7(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (gen_regsSR & CF)//cond7())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    return 6;
}

static int retcc8(cpu_t *c) // RET cc    10110000 1111cccc
{
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    //else
}

static int retcc9(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (cond9())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    return 6;
}

static int retccA(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (condA())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    return 6;
}

static int retccB(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (condB())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    return 6;
}

static int retccC(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (condC())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retccD(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (condD())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    else
        return 6;
}

static int retccE(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (notCondE())
        return 6;
    SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
    return 12;
}

static int retccF(cpu_t *c) // RET cc    10110000 1111cccc
{
    if (condF())
    {
        SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= 4;
        return 12;
    }
    return 6;
}

static int retd(cpu_t *c)  // RETD d16    00001111 xxxxxxxx xxxxxxxx
{
    signed short d16 = readword();

    SETPC(mem_readL(gen_regsXSP));
    gen_regsXSP+= d16 + 4;
    return 9;
}

static int NGP_RAMFUNC(reti)(cpu_t *c)  // RETI     00000111
{
    gen_regsSR = mem_readW(gen_regsXSP);
    SETPC(mem_readL(gen_regsXSP+2));
    gen_regsXSP+= 6;
    set_cregs();
    ngp_irq_poll();
    return 12;
}

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// undefined /////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int udef(cpu_t *c)
{
    NGPLOG("undefined instruction before %06X\n", (unsigned)gen_regsPC);
    return 1;
}

// 00011111: not an instruction of the CPU. The replacement BIOS has it at the
// address of every system call.
static int biosop(cpu_t *c)
{
    int n = ngp_bios_entry(gen_regsPC - 1);

    if (n < 0)
        return udef(c);
    ngp_bios_call(n);
    return 8;
}

static const op_t decode_table80[256] =
    {
        udef,  udef,  udef,  udef,  pushM00, udef,  rld00,  rrd00,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldi,  ldir,  ldd,  lddr,  cpiB,  cpirB,  cpdB,  cpdrB,
        udef,  ld16M00, udef,  udef,  udef,  udef,  udef,  udef,
        ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        exMRB00, exMRB00, exMRB00, exMRB00, exMRB00, exMRB00, exMRB00, exMRB00,
        addMI00, adcMI00, subMI00, sbcMI00, andMI00, xorMI00, orMI00,  cpMI00,
        //
        mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00,
        mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00,
        divRMB00, divRMB00, divRMB00, divRMB00, divRMB00, divRMB00, divRMB00, divRMB00,
        divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00,
        inc3M00, inc3M00, inc3M00, inc3M00, inc3M00, inc3M00, inc3M00, inc3M00,
        dec3M00, dec3M00, dec3M00, dec3M00, dec3M00, dec3M00, dec3M00, dec3M00,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        rlcM00,  rrcM00,  rlM00,  rrM00,  slaM00,  sraM00,  sllM00,  srlM00,
        //
        addRMB00, addRMB00, addRMB00, addRMB00, addRMB00, addRMB00, addRMB00, addRMB00,
        addMRB00, addMRB00, addMRB00, addMRB00, addMRB00, addMRB00, addMRB00, addMRB00,
        adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00,
        adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00,
        subRMB00, subRMB00, subRMB00, subRMB00, subRMB00, subRMB00, subRMB00, subRMB00,
        subMRB00, subMRB00, subMRB00, subMRB00, subMRB00, subMRB00, subMRB00, subMRB00,
        sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00,
        sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00,
        //
        andRMB00, andRMB00, andRMB00, andRMB00, andRMB00, andRMB00, andRMB00, andRMB00,
        andMRB00, andMRB00, andMRB00, andMRB00, andMRB00, andMRB00, andMRB00, andMRB00,
        xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00,
        xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00,
        orRMB00, orRMB00, orRMB00, orRMB00, orRMB00, orRMB00, orRMB00, orRMB00,
        orMRB00, orMRB00, orMRB00, orMRB00, orMRB00, orMRB00, orMRB00, orMRB00,
        cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00,
        cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00
    };
// x0010xxx xxxxxxxx
static const op_t decode_table90[256] =
    {
        udef,  udef,  udef,  udef,  pushwM10, udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldiw,  ldirw,  lddw,  lddrw,  cpiW,  cpirW,  cpdW,  cpdrW,
        udef,  ldw16M10, udef,  udef,  udef,  udef,  udef,  udef,
        ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10,
        addwMI10, adcwMI10, subwMI10, sbcwMI10, andwMI10, xorwMI10, orwMI10, cpwMI10,
        //
        mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10,
        mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10,
        divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10,
        divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10,
        incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10,
        decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        rlcwM10, rrcwM10, rlwM10,  rrwM10,  slawM10, srawM10, sllwM10, srlwM10,
        //
        addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10,
        addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10,
        adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10,
        adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10,
        subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10,
        subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10,
        sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10,
        sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10,
        //
        andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10,
        andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10,
        xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10,
        xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10,
        orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10,
        orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10,
        cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10,
        cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10
    };
// x0011xxx xxxxxxxx
static const op_t decode_table98[256] =
    {
        udef,  udef,  udef,  udef,  pushwM10, udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  ldw16M10, udef,  udef,  udef,  udef,  udef,  udef,
        ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10,
        addwMI10, adcwMI10, subwMI10, sbcwMI10, andwMI10, xorwMI10, orwMI10, cpwMI10,
        //
        mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10,
        mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10,
        divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10,
        divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10,
        incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10,
        decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        rlcwM10, rrcwM10, rlwM10,  rrwM10,  slawM10, srawM10, sllwM10, srlwM10,
        //
        addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10,
        addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10,
        adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10,
        adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10,
        subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10,
        subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10,
        sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10,
        sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10,
        //
        andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10,
        andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10,
        xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10,
        xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10,
        orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10,
        orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10,
        cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10,
        cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10
    };
// x0100xxx xxxxxxxx
static const op_t decode_tableA0[256] =
    {
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef , udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        addRML20, addRML20, addRML20, addRML20, addRML20, addRML20, addRML20, addRML20,
        addMRL20, addMRL20, addMRL20, addMRL20, addMRL20, addMRL20, addMRL20, addMRL20,
        adcRML20, adcRML20, adcRML20, adcRML20, adcRML20, adcRML20, adcRML20, adcRML20,
        adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20,
        subRML20, subRML20, subRML20, subRML20, subRML20, subRML20, subRML20, subRML20,
        subMRL20, subMRL20, subMRL20, subMRL20, subMRL20, subMRL20, subMRL20, subMRL20,
        sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20,
        sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20,
        //
        andRML20, andRML20, andRML20, andRML20, andRML20, andRML20, andRML20, andRML20,
        andMRL20, andMRL20, andMRL20, andMRL20, andMRL20, andMRL20, andMRL20, andMRL20,
        xorRML20, xorRML20, xorRML20, xorRML20, xorRML20, xorRML20, xorRML20, xorRML20,
        xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20,
        orRML20, orRML20, orRML20, orRML20, orRML20, orRML20, orRML20, orRML20,
        orMRL20, orMRL20, orMRL20, orMRL20, orMRL20, orMRL20, orMRL20, orMRL20,
        cpRML20, cpRML20, cpRML20, cpRML20, cpRML20, cpRML20, cpRML20, cpRML20,
        cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20
    };
// x0110xxx xxxxxxxx
static const op_t decode_tableB0[256] =
    {
        ldMI30,  udef,  ldwMI30, udef,  popM30,  udef,  popwM30, udef,
        udef,  udef,  udef,  udef,  udef , udef,  udef,  udef,
        udef,  udef,  udef,  udef,  ldM1630, udef,  ldwM1630, udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30,
        andcfAM30, orcfAM30, xorcfAM30, ldcfAM30, stcfAM30, udef,  udef,  udef,
        ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W,
        udef,  udef,  udef , udef,  udef,  udef,  udef,  udef,
        ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef , udef,  udef,  udef,  udef,  udef,  udef,
        //
        andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30,
        orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30,
        xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30,
        ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30,
        stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30,
        tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30,
        res3M30, res3M30, res3M30, res3M30, res3M30, res3M30, res3M30, res3M30,
        set3M30, set3M30, set3M30, set3M30, set3M30, set3M30, set3M30, set3M30,
        //
        chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30,
        bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30,
        jpccM300, jpccM301, jpccM302, jpccM303, jpccM304, jpccM305, jpccM306, jpccM307,
        jpccM308, jpccM309, jpccM30A, jpccM30B, jpccM30C, jpccM30D, jpccM30E, jpccM30F,
        callccM300, callccM301, callccM302, callccM303, callccM304, callccM305, callccM306, callccM307,
        callccM308, callccM309, callccM30A, callccM30B, callccM30C, callccM30D, callccM30E, callccM30F,
        retcc0,  retcc1,  retcc2,  retcc3,  retcc4,  retcc5,  retcc6,  retcc7,
        retcc8,  retcc9,  retccA,  retccB,  retccC,  retccD,  retccE,  retccF
    };
// x0111xxx xxxxxxxx
static const op_t decode_tableB8[256] =
    {
        ldMI30,  udef,  ldwMI30, udef,  popM30,  udef,  popwM30, udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  ldM1630, udef,  ldwM1630, udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30,
        andcfAM30, orcfAM30, xorcfAM30, ldcfAM30, stcfAM30, udef,  udef,  udef,
        ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30,
        orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30,
        xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30,
        ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30,
        stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30,
        tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30,
        res3M30, res3M30, res3M30, res3M30, res3M30, res3M30, res3M30, res3M30,
        set3M30, set3M30, set3M30, set3M30, set3M30, set3M30, set3M30, set3M30,
        //
        chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30,
        bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30,
        jpccM300, jpccM301, jpccM302, jpccM303, jpccM304, jpccM305, jpccM306, jpccM307,
        jpccM308, jpccM309, jpccM30A, jpccM30B, jpccM30C, jpccM30D, jpccM30E, jpccM30F,
        callccM300, callccM301, callccM302, callccM303, callccM304, callccM305, callccM306, callccM307,
        callccM308, callccM309, callccM30A, callccM30B, callccM30C, callccM30D, callccM30E, callccM30F,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef
    };
// x1000xxx xxxxxxxx
static const op_t decode_tableC0[256] =
    {
        udef,  udef,  udef,  udef,  pushM00, udef,  rld00,  rrd00,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  ld16M00, udef,  udef,  udef,  udef,  udef,  udef,
        ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,  ldRM00,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        exMRB00, exMRB00, exMRB00, exMRB00, exMRB00, exMRB00, exMRB00, exMRB00,
        addMI00, adcMI00, subMI00, sbcMI00, andMI00, xorMI00, orMI00,  cpMI00,
        //
        mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00, mulRMB00,
        mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00, mulsRMB00,
        divRMB00, divRMB00, divRMB00, divRMB00, divRMB00, divRMB00, divRMB00, divRMB00,
        divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00, divsRMB00,
        inc3M00, inc3M00, inc3M00, inc3M00, inc3M00, inc3M00, inc3M00, inc3M00,
        dec3M00, dec3M00, dec3M00, dec3M00, dec3M00, dec3M00, dec3M00, dec3M00,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        rlcM00,  rrcM00,  rlM00,  rrM00,  slaM00,  sraM00,  sllM00,  srlM00,
        //
        addRMB00, addRMB00, addRMB00, addRMB00, addRMB00, addRMB00, addRMB00, addRMB00,
        addMRB00, addMRB00, addMRB00, addMRB00, addMRB00, addMRB00, addMRB00, addMRB00,
        adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00, adcRMB00,
        adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00, adcMRB00,
        subRMB00, subRMB00, subRMB00, subRMB00, subRMB00, subRMB00, subRMB00, subRMB00,
        subMRB00, subMRB00, subMRB00, subMRB00, subMRB00, subMRB00, subMRB00, subMRB00,
        sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00, sbcRMB00,
        sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00, sbcMRB00,
        //
        andRMB00, andRMB00, andRMB00, andRMB00, andRMB00, andRMB00, andRMB00, andRMB00,
        andMRB00, andMRB00, andMRB00, andMRB00, andMRB00, andMRB00, andMRB00, andMRB00,
        xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00, xorRMB00,
        xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00, xorMRB00,
        orRMB00, orRMB00, orRMB00, orRMB00, orRMB00, orRMB00, orRMB00, orRMB00,
        orMRB00, orMRB00, orMRB00, orMRB00, orMRB00, orMRB00, orMRB00, orMRB00,
        cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00, cpRMB00,
        cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00, cpMRB00
    };
// x1001xxx xxxxxxxx
static const op_t decode_tableC8[256] =
    {
        udef,  udef,  udef,  ldrIB,  pushrB,  poprB,  cplrB,  negrB,
        mulrIB,  mulsrIB, divrIB,  divsrIB, udef,  udef,  udef,  udef,
        daar,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  djnzB,  udef,  udef,  udef,
        andcf4rB, orcf4rB, xorcf4rB, ldcf4rB, stcf4rB, udef,  udef,  udef,
        andcfArB, orcfArB, xorcfArB, ldcfArB, stcfArB, udef,  ldccrB,  ldcrcB,
        res4rB,  set4rB,  chg4rB,  bit4rB,  tset4rB, udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        mulRrB,  mulRrB,  mulRrB,  mulRrB,  mulRrB,  mulRrB,  mulRrB,  mulRrB,
        mulsRrB, mulsRrB, mulsRrB, mulsRrB, mulsRrB, mulsRrB, mulsRrB, mulsRrB,
        divRrB,  divRrB,  divRrB,  divRrB,  divRrB,  divRrB,  divRrB,  divRrB,
        divsRrB, divsRrB, divsRrB, divsRrB, divsRrB, divsRrB, divsRrB, divsRrB,
        inc3rB,  inc3rB,  inc3rB,  inc3rB,  inc3rB,  inc3rB,  inc3rB,  inc3rB,
        dec3rB,  dec3rB,  dec3rB,  dec3rB,  dec3rB,  dec3rB,  dec3rB,  dec3rB,
        sccB0,  sccB1,  sccB2,  sccB3,  sccB4,  sccB5,  sccB6,  sccB7,
        sccB8,  sccB9,  sccBA,  sccBB,  sccBC,  sccBD,  sccBE,  sccBF,
        //
        addRrB,  addRrB,  addRrB,  addRrB,  addRrB,  addRrB,  addRrB,  addRrB,
        ldRrB,  ldRrB,  ldRrB,  ldRrB,  ldRrB,  ldRrB,  ldRrB,  ldRrB,
        adcRrB,  adcRrB,  adcRrB,  adcRrB,  adcRrB,  adcRrB,  adcRrB,  adcRrB,
        ldrRB,  ldrRB,  ldrRB,  ldrRB,  ldrRB,  ldrRB,  ldrRB,  ldrRB,
        subRrB,  subRrB,  subRrB,  subRrB,  subRrB,  subRrB,  subRrB,  subRrB,
        ldr3B,  ldr3B,  ldr3B,  ldr3B,  ldr3B,  ldr3B,  ldr3B,  ldr3B,
        sbcRrB,  sbcRrB,  sbcRrB,  sbcRrB,  sbcRrB,  sbcRrB,  sbcRrB,  sbcRrB,
        exRrB,  exRrB,  exRrB,  exRrB,  exRrB,  exRrB,  exRrB,  exRrB,
        //
        andRrB,  andRrB,  andRrB,  andRrB,  andRrB,  andRrB,  andRrB,  andRrB,
        addrIB,  adcrIB,  subrIB,  sbcrIB,  andrIB,  xorrIB,  orrIB,  cprIB,
        xorRrB,  xorRrB,  xorRrB,  xorRrB,  xorRrB,  xorRrB,  xorRrB,  xorRrB,
        cpr3B,  cpr3B,  cpr3B,  cpr3B,  cpr3B,  cpr3B,  cpr3B,  cpr3B,
        orRrB,  orRrB,  orRrB,  orRrB,  orRrB,  orRrB,  orRrB,  orRrB,
        rlc4rB,  rrc4rB,  rl4rB,  rr4rB,  sla4rB,  sra4rB,  sll4rB,  srl4rB,
        cpRrB,  cpRrB,  cpRrB,  cpRrB,  cpRrB,  cpRrB,  cpRrB,  cpRrB,
        rlcArB,  rrcArB,  rlArB,  rrArB,  slaArB,  sraArB,  sllArB,  srlArB
    };
// x1010xxx xxxxxxxx
static const op_t decode_tableD0[256] =
    {
        udef,  udef,  udef,  udef,  pushwM10, udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  ldw16M10, udef,  udef,  udef,  udef,  udef,  udef,
        ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,  ldRM10,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10, exMRW10,
        addwMI10, adcwMI10, subwMI10, sbcwMI10, andwMI10, xorwMI10, orwMI10, cpwMI10,
        //
        mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10, mulRMW10,
        mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10, mulsRMW10,
        divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10, divRMW10,
        divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10, divsRMW10,
        incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10, incw3M10,
        decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10, decw3M10,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        rlcwM10, rrcwM10, rlwM10,  rrwM10,  slawM10, srawM10, sllwM10, srlwM10,
        //
        addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10, addRMW10,
        addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10, addMRW10,
        adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10, adcRMW10,
        adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10, adcMRW10,
        subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10, subRMW10,
        subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10, subMRW10,
        sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10, sbcRMW10,
        sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10, sbcMRW10,
        //
        andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10, andRMW10,
        andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10, andMRW10,
        xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10, xorRMW10,
        xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10, xorMRW10,
        orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10, orRMW10,
        orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10, orMRW10,
        cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10, cpRMW10,
        cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10, cpMRW10
    };
// x1011xxx xxxxxxxx
static const op_t decode_tableD8[256] =
    {
        udef,  udef,  udef,  ldrIW,  pushrW,  poprW,  cplrW,  negrW,
        mulrIW,  mulsrIW, divrIW,  divsrIW, udef,  udef,  bs1f,  bs1b,
        udef,  udef,  extzrW,  extsrW,  paarW,  udef,  mirrr,  udef,
        udef,  mular,  udef,  udef,  djnzW,  udef,  udef,  udef,
        andcf4rW, orcf4rW, xorcf4rW, ldcf4rW, stcf4rW, udef,  udef,  udef,
        andcfArW, orcfArW, xorcfArW, ldcfArW, stcfArW, udef,  ldccrW,  ldcrcW,
        res4rW,  set4rW,  chg4rW,  bit4rW,  tset4rW, udef,  udef,  udef,
        minc1,  minc2,  minc4,  udef,  mdec1,  mdec2,  mdec4,  udef,
        //
        mulRrW,  mulRrW,  mulRrW,  mulRrW,  mulRrW,  mulRrW,  mulRrW,  mulRrW,
        mulsRrW, mulsRrW, mulsRrW, mulsRrW, mulsRrW, mulsRrW, mulsRrW, mulsRrW,
        divRrW,  divRrW,  divRrW,  divRrW,  divRrW,  divRrW,  divRrW,  divRrW,
        divsRrW, divsRrW, divsRrW, divsRrW, divsRrW, divsRrW, divsRrW, divsRrW,
        inc3rW,  inc3rW,  inc3rW,  inc3rW,  inc3rW,  inc3rW,  inc3rW,  inc3rW,
        dec3rW,  dec3rW,  dec3rW,  dec3rW,  dec3rW,  dec3rW,  dec3rW,  dec3rW,
        sccW0,  sccW1,  sccW2,  sccW3,  sccW4,  sccW5,  sccW6,  sccW7,
        sccW8,  sccW9,  sccWA,  sccWB,  sccWC,  sccWD,  sccWE,  sccWF,
        //
        addRrW,  addRrW,  addRrW,  addRrW,  addRrW,  addRrW,  addRrW,  addRrW,
        ldRrW,  ldRrW,  ldRrW,  ldRrW,  ldRrW,  ldRrW,  ldRrW,  ldRrW,
        adcRrW,  adcRrW,  adcRrW,  adcRrW,  adcRrW,  adcRrW,  adcRrW,  adcRrW,
        ldrRW,  ldrRW,  ldrRW,  ldrRW,  ldrRW,  ldrRW,  ldrRW,  ldrRW,
        subRrW,  subRrW,  subRrW,  subRrW,  subRrW,  subRrW,  subRrW,  subRrW,
        ldr3W,  ldr3W,  ldr3W,  ldr3W,  ldr3W,  ldr3W,  ldr3W,  ldr3W,
        sbcRrW,  sbcRrW,  sbcRrW,  sbcRrW,  sbcRrW,  sbcRrW,  sbcRrW,  sbcRrW,
        exRrW,  exRrW,  exRrW,  exRrW,  exRrW,  exRrW,  exRrW,  exRrW,
        //
        andRrW,  andRrW,  andRrW,  andRrW,  andRrW,  andRrW,  andRrW,  andRrW,
        addrIW,  adcrIW,  subrIW,  sbcrIW,  andrIW,  xorrIW,  orrIW,  cprIW,
        xorRrW,  xorRrW,  xorRrW,  xorRrW,  xorRrW,  xorRrW,  xorRrW,  xorRrW,
        cpr3W,  cpr3W,  cpr3W,  cpr3W,  cpr3W,  cpr3W,  cpr3W,  cpr3W,
        orRrW,  orRrW,  orRrW,  orRrW,  orRrW,  orRrW,  orRrW,  orRrW,
        rlc4rW,  rrc4rW,  rl4rW,  rr4rW,  sla4rW,  sra4rW,  sll4rW,  srl4rW,
        cpRrW,  cpRrW,  cpRrW,  cpRrW,  cpRrW,  cpRrW,  cpRrW,  cpRrW,
        rlcArW,  rrcArW,  rlArW,  rrArW,  slaArW,  sraArW,  sllArW,  srlArW
    };
// x1100xxx xxxxxxxx
static const op_t decode_tableE0[256] =
    {
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,  ldRM20,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef , udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        addRML20, addRML20, addRML20, addRML20, addRML20, addRML20, addRML20, addRML20,
        addMRL20, addMRL20, addMRL20, addMRL20, addMRL20, addMRL20, addMRL20, addMRL20,
        adcRML20, adcRML20, adcRML20, adcRML20, adcRML20, adcRML20, adcRML20, adcRML20,
        adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20, adcMRL20,
        subRML20, subRML20, subRML20, subRML20, subRML20, subRML20, subRML20, subRML20,
        subMRL20, subMRL20, subMRL20, subMRL20, subMRL20, subMRL20, subMRL20, subMRL20,
        sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20, sbcRML20,
        sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20, sbcMRL20,
        //
        andRML20, andRML20, andRML20, andRML20, andRML20, andRML20, andRML20, andRML20,
        andMRL20, andMRL20, andMRL20, andMRL20, andMRL20, andMRL20, andMRL20, andMRL20,
        xorRML20, xorRML20, xorRML20, xorRML20, xorRML20, xorRML20, xorRML20, xorRML20,
        xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20, xorMRL20,
        orRML20, orRML20, orRML20, orRML20, orRML20, orRML20, orRML20, orRML20,
        orMRL20, orMRL20, orMRL20, orMRL20, orMRL20, orMRL20, orMRL20, orMRL20,
        cpRML20, cpRML20, cpRML20, cpRML20, cpRML20, cpRML20, cpRML20, cpRML20,
        cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20, cpMRL20
    };
// x1101xxx xxxxxxxx
static const op_t decode_tableE8[256] =
    {
        udef,  udef,  udef,  ldrIL,  pushrL,  poprL,  udef,  udef,
        udef,  udef,  udef,  udef,  link,  unlk,  udef,  udef,
        udef,  udef,  extzrL,  extsrL,  paarL,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  ldccrL,  ldcrcL,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        inc3rL,  inc3rL,  inc3rL,  inc3rL,  inc3rL,  inc3rL,  inc3rL,  inc3rL,
        dec3rL,  dec3rL,  dec3rL,  dec3rL,  dec3rL,  dec3rL,  dec3rL,  dec3rL,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        addRrL,  addRrL,  addRrL,  addRrL,  addRrL,  addRrL,  addRrL,  addRrL,
        ldRrL,  ldRrL,  ldRrL,  ldRrL,  ldRrL,  ldRrL,  ldRrL,  ldRrL,
        adcRrL,  adcRrL,  adcRrL,  adcRrL,  adcRrL,  adcRrL,  adcRrL,  adcRrL,
        ldrRL,  ldrRL,  ldrRL,  ldrRL,  ldrRL,  ldrRL,  ldrRL,  ldrRL,
        subRrL,  subRrL,  subRrL,  subRrL,  subRrL,  subRrL,  subRrL,  subRrL,
        ldr3L,  ldr3L,  ldr3L,  ldr3L,  ldr3L,  ldr3L,  ldr3L,  ldr3L,
        sbcRrL,  sbcRrL,  sbcRrL,  sbcRrL,  sbcRrL,  sbcRrL,  sbcRrL,  sbcRrL,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //
        andRrL,  andRrL,  andRrL,  andRrL,  andRrL,  andRrL,  andRrL,  andRrL,
        addrIL,  adcrIL,  subrIL,  sbcrIL,  andrIL,  xorrIL,  orrIL,  cprIL,
        xorRrL,  xorRrL,  xorRrL,  xorRrL,  xorRrL,  xorRrL,  xorRrL,  xorRrL,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        orRrL,  orRrL,  orRrL,  orRrL,  orRrL,  orRrL,  orRrL,  orRrL,
        rlc4rL,  rrc4rL,  rl4rL,  rr4rL,  sla4rL,  sra4rL,  sll4rL,  srl4rL,
        cpRrL,  cpRrL,  cpRrL,  cpRrL,  cpRrL,  cpRrL,  cpRrL,  cpRrL,
        rlcArL,  rrcArL,  rlArL,  rrArL,  slaArL,  sraArL,  sllArL,  srlArL
    };
// x1110xxx xxxxxxxx
static const op_t decode_tableF0[256] =
    {
        //00
        ldMI30,  udef,  ldwMI30, udef,  popM30,  udef,  popwM30, udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  ldM1630, udef,  ldwM1630, udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30, ldaRMW30,
        andcfAM30, orcfAM30, xorcfAM30, ldcfAM30, stcfAM30, udef,  udef,  udef,
        ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30, ldaRML30,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //40
        ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B, ldMR30B,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W, ldMR30W,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L, ldMR30L,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        //80
        andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30, andcf3M30,
        orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30, orcf3M30,
        xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30, xorcf3M30,
        ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30, ldcf3M30,
        stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30, stcf3M30,
        tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30, tset3M30,
        res3M30, res3M30, res3M30, res3M30, res3M30, res3M30, res3M30, res3M30,
        set3M30, set3M30, set3M30, set3M30, set3M30, set3M30, set3M30, set3M30,
        chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30, chg3M30,
        bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30, bit3M30,
        jpccM300, jpccM301, jpccM302, jpccM303, jpccM304, jpccM305, jpccM306, jpccM307,
        jpccM308, jpccM309, jpccM30A, jpccM30B, jpccM30C, jpccM30D, jpccM30E, jpccM30F,
        callccM300, callccM301, callccM302, callccM303, callccM304, callccM305, callccM306, callccM307,
        callccM308, callccM309, callccM30A, callccM30B, callccM30C, callccM30D, callccM30E, callccM30F,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
        udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
    };

//////////////////////////////////////////////////////////////////////////////
//////////////////////// decode instructions /////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static int decode80(cpu_t *c)  // (XWA) (XBC) (XDE) (XHL) (XIX) (XIY) (XIZ) (XSP) scr.B
{
    mem = *cregsL[opcode&7];
    memB = mem_readB(mem);
    lastbyte = readbyte();
    return decode_table80[lastbyte](c);
}

static int decode88(cpu_t *c)  // (XWA+d) (XBC+d) (XDE+d) (XHL+d) (XIX+d) (XIY+d) (XIZ+d) (XSP+d) scr.B
{
    mem = (*cregsL[opcode&7])+(signed char)readbyteSetLastbyte();
    memB = mem_readB(mem);
    return 2 + decode_table80[lastbyte](c);
}

static int decode90(cpu_t *c)  // (XWA) (XBC) (XDE) (XHL) (XIX) (XIY) (XIZ) (XSP) scr.W
{
    mem = *cregsL[opcode&7];
    memW = mem_readW(mem);
    lastbyte = readbyte();
    return decode_table90[lastbyte](c);
}

static int NGP_RAMFUNC(decode98)(cpu_t *c)  // (XWA+d) (XBC+d) (XDE+d) (XHL+d) (XIX+d) (XIY+d) (XIZ+d) (XSP+d) scr.W
{
    mem = (*cregsL[opcode&7])+(signed char)readbyteSetLastbyte();
    memW = mem_readW(mem);
    return 2 + decode_table98[lastbyte](c);
}

static int decodeA0(cpu_t *c)  // (XWA) (XBC) (XDE) (XHL) (XIX) (XIY) (XIZ) (XSP) scr.L
{
    mem = *cregsL[opcode&7];
    memL = mem_readL(mem);
    lastbyte = readbyte();
    return decode_tableA0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeA8)(cpu_t *c)  // (XWA+d) (XBC+d) (XDE+d) (XHL+d) (XIX+d) (XIY+d) (XIZ+d) (XSP+d) scr.L
{
    mem = (*cregsL[opcode&7])+(signed char)readbyteSetLastbyte();
    memL = mem_readL(mem);
    return 2 + decode_tableA0[lastbyte](c);
}

static int decodeB0(cpu_t *c)  // (XWA) (XBC) (XDE) (XHL) (XIX) (XIY) (XIZ) (XSP) dst
{
    mem = *cregsL[opcode&7];
    lastbyte = readbyte();
    return decode_tableB0[lastbyte](c);
}

static int decodeB8(cpu_t *c)  // (XWA+d) (XBC+d) (XDE+d) (XHL+d) (XIX+d) (XIY+d) (XIZ+d) (XSP+d) dst
{
    mem = (*cregsL[opcode&7])+(signed char)readbyteSetLastbyte();
    return 2 + decode_tableB8[lastbyte](c);
}

static int decodeBB(cpu_t *c)  // (XWA+d) (XBC+d) (XDE+d) (XHL+d) (XIX+d) (XIY+d) (XIZ+d) (XSP+d) dst
{
    mem = (*cregsL[opcode&7])+(signed char)readbyteSetLastbyte();
    return 2 + decode_tableB8[lastbyte](c);
}

static int decodeC0(cpu_t *c)  // (n)                scr.B
{
    mem = readbyteSetLastbyte();
    memB = mem_readB(mem);
    return 2 + decode_tableC0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeC1)(cpu_t *c)  //   (nn)             scr.B
{
    mem = readwordSetLastbyte();
    memB = mem_readB(mem);
    return 2 + decode_tableC0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeC2)(cpu_t *c)  //     (nnn)           scr.B
{
    mem = read24SetLastbyte();
    memB = mem_readB(mem);
    return 3 + decode_tableC0[lastbyte](c);
}

static int decodeC3(cpu_t *c)  //       (mem)         scr.B
{
    unsigned char reg = readbyte();
    signed short d16;
    int    retval = 0;

    switch(reg&0x03)
    {
        case 0x00:
        mem = *PRL(reg);
        retval = 5;
        break;
        case 0x01:
        mem = *PRL(reg)+(signed short)readword();
        retval = 5;
        break;
        case 0x02:
        break;
        case 0x03:
        switch (reg)
        {
            case 0x03:
            reg = readbyte();
            mem = *PRL(reg)+(signed char)(*PRB(readbyte()));
            retval = 8;
            break;
            case 0x07:
            reg = readbyte();
            mem = *PRL(reg)+(signed short)(*PRW(readbyte()));
            retval = 8;
            break;
            case 0x13:
            d16 = (signed short)readword();
            mem = gen_regsPC + d16;
            retval = 8;
            break;
            default:
            break;
        }
    }
    memB = mem_readB(mem);
    lastbyte = readbyte();
    return retval + decode_tableC0[lastbyte](c);
}

static int decodeC4(cpu_t *c)  //         (-xrr)       scr.B
{
    unsigned char reg = readbyteSetLastbyte();

    mem = ((*PRL(reg))-= 1<<(reg&3));  // pre-decrement
    memB = mem_readB(mem);
    return 3 + decode_tableC0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeC5)(cpu_t *c)  //           (xrr+)     scr.B
{
    unsigned char reg = readbyteSetLastbyte();

    mem = *PRL(reg);
    memB = mem_readB(mem);
    *PRL(reg)+= 1<<(reg&3);    // post-increment
    return 3 + decode_tableC0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeC7)(cpu_t *c)  // r                reg.B
{
    regB = PRB(readbyteSetLastbyte());
    return 1 + decode_tableC8[lastbyte](c);
}

static int NGP_RAMFUNC(decodeC8)(cpu_t *c)  // W  A  B  C  D  E  H  L  reg.B
{
    regB = cregsB[opcode&7];
    lastbyte = readbyte();
    return decode_tableC8[lastbyte](c);
}

static int decodeD0(cpu_t *c)  // (n)                scr.W
{
    mem = readbyteSetLastbyte();
    memW = mem_readW(mem);
    return 2 + decode_tableD0[lastbyte](c);
}

static int decodeD1(cpu_t *c)  //   (nn)             scr.W
{
    mem = readwordSetLastbyte();
    memW = mem_readW(mem);
    return 2 + decode_tableD0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeD2)(cpu_t *c)  //     (nnn)           scr.W
{
    mem = read24SetLastbyte();
    memW = mem_readW(mem);
    return 3 + decode_tableD0[lastbyte](c);
}

static int decodeD3(cpu_t *c)  //       (mem)         scr.W
{
    unsigned char reg = readbyte();
    signed short d16;
    int    retval = 0;

    switch(reg&0x03)
    {
        case 0x00:
        mem = *PRL(reg);
        retval = 5;
        break;
        case 0x01:
        mem = *PRL(reg)+(signed short)readword();
        retval = 5;
        break;
        case 0x02:
        break;
        case 0x03:
        switch (reg)
        {
            case 0x03:
            reg = readbyte();
            mem = *PRL(reg)+(signed char)(*PRB(readbyte()));
            retval = 8;
            break;
            case 0x07:
            reg = readbyte();
            mem = *PRL(reg)+(signed short)(*PRW(readbyte()));
            retval = 8;
            break;
            case 0x13:
            d16 = (signed short)readword();
            mem = gen_regsPC + d16;
            retval = 8;
            break;
            default:
            break;
        }
    }
    memW = mem_readW(mem);
    lastbyte = readbyte();
    return retval + decode_tableD0[lastbyte](c);
}

static int decodeD4(cpu_t *c)  //         (-xrr)       scr.W
{
    unsigned char reg = readbyteSetLastbyte();

    mem = ((*PRL(reg))-= 1<<(reg&3)); // pre-decrement
    memW = mem_readW(mem);
    return 3 + decode_tableD0[lastbyte](c);
}

static int decodeD5(cpu_t *c)  //           (xrr+)     scr.W
{
    unsigned char reg = readbyteSetLastbyte();

    mem = (*PRL(reg));
    memW = mem_readW(mem);
    *PRL(reg)+= 1<<(reg&3);   // post-increment
    return 3 + decode_tableD0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeD7)(cpu_t *c)  // r                reg.W
{
    regW = PRW(readbyteSetLastbyte());
    return 1 + decode_tableD8[lastbyte](c);
}

static int NGP_RAMFUNC(decodeD8)(cpu_t *c)  // WA  BC  DE  HL  IX  IY  IZ  SP  reg.W
{
    regW = cregsW[opcode&7];
    lastbyte = readbyte();
    return decode_tableD8[lastbyte](c);
}

static int decodeE0(cpu_t *c)  // (n)                scr.L
{
    mem = readbyteSetLastbyte();
    memL = mem_readL(mem);
    return 2 + decode_tableE0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeE1)(cpu_t *c)  //   (nn)             scr.L
{
    mem = readwordSetLastbyte();
    memL = mem_readL(mem);
    return 2 + decode_tableE0[lastbyte](c);
}

static int decodeE2(cpu_t *c)  //     (nnn)           scr.L
{
    mem = read24SetLastbyte();
    memL = mem_readL(mem);
    return 3 + decode_tableE0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeE3)(cpu_t *c)  //       (mem)         scr.L
{
    unsigned char reg = readbyte();
    signed short d16;
    int    retval = 0;

    switch(reg&0x03)
    {
        case 0x00:
        mem = *PRL(reg);
        retval = 5;
        break;
        case 0x01:
        mem = *PRL(reg)+(signed short)readword();
        retval = 5;
        break;
        case 0x02:
        break;
        case 0x03:
        switch (reg)
        {
            case 0x03:
            reg = readbyte();
            mem = *PRL(reg)+(signed char)(*PRB(readbyte()));
            retval = 8;
            break;
            case 0x07:
            reg = readbyte();
            mem = *PRL(reg)+(signed short)(*PRW(readbyte()));
            retval = 8;
            break;
            case 0x13:
            d16 = (signed short)readword();
            mem = gen_regsPC + d16;
            retval = 8;
            break;
            default:
            break;
        }
    }
    memL = mem_readL(mem);
    lastbyte = readbyte();
    return retval + decode_tableE0[lastbyte](c);
}

static int decodeE4(cpu_t *c)  //         (-xrr)       scr.L
{
    unsigned char reg = readbyteSetLastbyte();

    mem = ((*PRL(reg))-= 1<<(reg&3)); // pre-decrement
    memL = mem_readL(mem);
    return 3 + decode_tableE0[lastbyte](c);
}

static int decodeE5(cpu_t *c)  //           (xrr+)     scr.L
{
    unsigned char reg = readbyteSetLastbyte();

    mem = (*PRL(reg));
    memL = mem_readL(mem);
    *PRL(reg)+= 1<<(reg&3);   // post-increment
    return 3 + decode_tableE0[lastbyte](c);
}

static int decodeE7(cpu_t *c)  // r                reg.L
{
    regL = PRL(readbyteSetLastbyte());
    return 1 + decode_tableE8[lastbyte](c);
}

static int decodeE8(cpu_t *c)  // XWA  XBC  XDE  XHL  XIX  XIY  XIZ  XSP  reg.L
{
    regL = cregsL[opcode&7];
    lastbyte = readbyte();
    return decode_tableE8[lastbyte](c);
}

static int decodeF0(cpu_t *c)  // (n)                dst
{
    mem = readbyteSetLastbyte();
    return 2 + decode_tableF0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeF1)(cpu_t *c)  //   (nn)             dst
{
   mem = readwordSetLastbyte();
   return 2 + decode_tableF0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeF2)(cpu_t *c)  //     (nnn)           dst
{
   mem = read24SetLastbyte();
   return 3 + decode_tableF0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeF3)(cpu_t *c)  //       (mem)         dst
{
   unsigned char reg = readbyte();
   signed short d16;
   int    retval = 0;

   switch(reg&0x03)
   {
      case 0x00:
         mem = *PRL(reg);
         retval = 5;
         break;
      case 0x01:
         mem = *PRL(reg)+(signed short)readword();
         retval = 5;
         break;
      case 0x02:
         break;
      case 0x03:
         switch(reg)
         {
            case 0x03:
               reg = readbyte();
               mem = *PRL(reg)+(signed char)(*PRB(readbyte()));
               retval = 8;
               break;
            case 0x07:
               reg = readbyte();
               mem = *PRL(reg)+(signed short)(*PRW(readbyte()));
               retval = 8;
               break;
            case 0x13:
               d16 = (signed short)readword();
               mem = gen_regsPC + d16;
               retval = 8;
               break;
            default:
               break;
         }
   }
   lastbyte = readbyte();
   return retval + decode_tableF0[lastbyte](c);
}

static int decodeF4(cpu_t *c)  //         (-xrr)       dst
{
    unsigned char reg;

    reg = readbyteSetLastbyte();
    mem = (*PRL(reg)-= 1<<(reg&3));
    return 3 + decode_tableF0[lastbyte](c);
}

static int NGP_RAMFUNC(decodeF5)(cpu_t *c)  //           (xrr+)     dst
{
   unsigned char reg = readbyteSetLastbyte();

   mem = *PRL(reg);
   *PRL(reg)+= 1<<(reg&3);    // post-increment
   return 3 + decode_tableF0[lastbyte](c);
}

// main instruction decode table
static const op_t instr_table[256]=
{
   nop,  normal,  pushsr,  popsr,  tmax,  halt,  ei,   reti,
   ld8I,  pushI,  ldw8I,  pushwI,  incf,  decf,  ret,  retd,
   rcf,  scf,  ccf,  zcf,  pushA,  popA,  exFF,  ldf,
   pushF,  popF,  jp16,  jp24,  call16,  call24,  calr,  biosop,
   ldRIB,  ldRIB,  ldRIB,  ldRIB,  ldRIB,  ldRIB,  ldRIB,  ldRIB,
   pushRW,  pushRW,  pushRW,  pushRW,  pushRW,  pushRW,  pushRW,  pushRW,
   ldRIW,  ldRIW,  ldRIW,  ldRIW,  ldRIW,  ldRIW,  ldRIW,  ldRIW,
   pushRL,  pushRL,  pushRL,  pushRL,  pushRL,  pushRL,  pushRL,  pushRL,
   //
   ldRIL,  ldRIL,  ldRIL,  ldRIL,  ldRIL,  ldRIL,  ldRIL,  ldRIL,
   popRW,  popRW,  popRW,  popRW,  popRW,  popRW,  popRW,  popRW,
   udef,  udef,  udef,  udef,  udef,  udef,  udef,  udef,
   popRL,  popRL,  popRL,  popRL,  popRL,  popRL,  popRL,  popRL,
   jrcc0,  jrcc1,  jrcc2,  jrcc3,  jrcc4,  jrcc5,  jrcc6,  jrcc7,
   jrcc8,  jrcc9,  jrccA,  jrccB,  jrccC,  jrccD,  jrccE,  jrccF,
   jrlcc0,  jrlcc1,  jrlcc2,  jrlcc3,  jrlcc4,  jrlcc5,  jrlcc6,  jrlcc7,
   jrlcc8,  jrlcc9,  jrlccA,  jrlccB,  jrlccC,  jrlccD,  jrlccE,  jrlccF,
   //
   decode80, decode80, decode80, decode80, decode80, decode80, decode80, decode80,
   decode88, decode88, decode88, decode88, decode88, decode88, decode88, decode88,
   decode90, decode90, decode90, decode90, decode90, decode90, decode90, decode90,
   decode98, decode98, decode98, decode98, decode98, decode98, decode98, decode98,
   decodeA0, decodeA0, decodeA0, decodeA0, decodeA0, decodeA0, decodeA0, decodeA0,
   decodeA8, decodeA8, decodeA8, decodeA8, decodeA8, decodeA8, decodeA8, decodeA8,
   decodeB0, decodeB0, decodeB0, decodeB0, decodeB0, decodeB0, decodeB0, decodeB0,
   decodeB8, decodeB8, decodeB8, decodeBB, decodeB8, decodeB8, decodeB8, decodeB8,
   //
   decodeC0, decodeC1, decodeC2, decodeC3, decodeC4, decodeC5, udef,  decodeC7,
   decodeC8, decodeC8, decodeC8, decodeC8, decodeC8, decodeC8, decodeC8, decodeC8,
   decodeD0, decodeD1, decodeD2, decodeD3, decodeD4, decodeD5, udef,  decodeD7,
   decodeD8, decodeD8, decodeD8, decodeD8, decodeD8, decodeD8, decodeD8, decodeD8,
   decodeE0, decodeE1, decodeE2, decodeE3, decodeE4, decodeE5, udef,  decodeE7,
   decodeE8, decodeE8, decodeE8, decodeE8, decodeE8, decodeE8, decodeE8, decodeE8,
   decodeF0, decodeF1, decodeF2, decodeF3, decodeF4, decodeF5, udef,  ldx,
   swi,  swi,  swi,  swi,  swi,  swi,  swi,  swi
};

//////////////////////////////////////////////////////////////////////////////
////////////////////////////// running ///////////////////////////////////////
//////////////////////////////////////////////////////////////////////////////

static void link_registers(cpu_t *c)
{
    int i;

    for (i = 0; i < 16; i++)
        c->rbase[i] = (uint8_t *)c->dummy;
    for (i = 0; i < 4; i++)
        c->rbase[i] = (uint8_t *)&c->r[i * 4];
    c->rbase[0xF] = (uint8_t *)&c->r[16];
    for (i = 0; i < 4; i++)
        c->cR[4 + i] = &c->r[16 + i];
    ngp_cpu_banks(c);
    regB = (uint8_t *)c->dummy;
}

void ngp_cpu_relink(uint32_t pc)
{
    link_registers(&ngp_cpu);
    ngp_cpu_setpc(&ngp_cpu, pc);
}

void ngp_cpu_reset(uint32_t pc)
{
    cpu_t *c = &ngp_cpu;

    memset(c, 0, sizeof *c);
    gen_regsSR = 0xF800;        // interrupts off, MAX and SYSTEM mode, bank 0
    // what the BIOS leaves behind
    gen_regsXIX = 0xFF23C3;
    gen_regsXIY = 0xFF23DF;
    gen_regsXIZ = 0x006480;
    gen_regsXSP = 0x00006C00;
    ngp_cpu_relink(pc);
}

void NGP_RAMFUNC(ngp_cpu_run)(void)
{
    cpu_t *c = &ngp_cpu;

    while (c->icount > 0) {
        unsigned op = *my_pc++;
        opcode = op;
        c->icount -= instr_table[op](c) << c->shift;
    }
}

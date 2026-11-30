// NetMicro, MIT licence. ARMv4T has no LDREX/STREX: libatomic-style 4-byte atomics built on
// IRQ masking (single core, so this is sufficient). mrs/msr are ARM-only, so this file is built in ARM state
// while the rest of the image is Thumb.
#include <stdint.h>
#include <stdbool.h>
typedef unsigned int u32;

static inline u32 prvLock(void)
{
    u32 old, tmp;
    __asm volatile("mrs %0, cpsr\n\torr %1, %0, #0xC0\n\tmsr cpsr_c, %1" : "=r"(old), "=r"(tmp)::"memory");
    return old;
}
static inline void prvUnlock(u32 old)
{
    __asm volatile("msr cpsr_c, %0" ::"r"(old) : "memory");
}

#define ATOMIC_OP(name, expr)                                                                                          \
    u32 __atomic_fetch_##name##_4(volatile void *p, u32 v, int m)                                            \
    {                                                                                                                  \
        (void)m;                                                                                                       \
        u32 f = prvLock();                                                                                        \
        volatile u32 *q = (volatile u32 *)p;                                                                 \
        u32 o = *q;                                                                                               \
        *q = (expr);                                                                                                   \
        prvUnlock(f);                                                                                                  \
        return o;                                                                                                      \
    }

ATOMIC_OP(add, o + v)
ATOMIC_OP(sub, o - v)
ATOMIC_OP(and, o &v)
ATOMIC_OP(or, o | v)
ATOMIC_OP(xor, o ^ v)
ATOMIC_OP(nand, ~(o & v))

u32 __atomic_exchange_4(volatile void *p, u32 v, int m)
{
    (void)m;
    u32 f = prvLock();
    u32 o = *(volatile u32 *)p;
    *(volatile u32 *)p = v;
    prvUnlock(f);
    return o;
}

bool __atomic_compare_exchange_4(volatile void *p, void *expected, u32 desired, bool weak, int s, int fl)
{
    (void)weak; (void)s; (void)fl;
    u32 f = prvLock();
    u32 o = *(volatile u32 *)p;
    bool ok = (o == *(u32 *)expected);
    if (ok) { *(volatile u32 *)p = desired; } else { *(u32 *)expected = o; }
    prvUnlock(f);
    return ok;
}

u32 __atomic_load_4(const volatile void *p, int m) { (void)m; return *(const volatile u32 *)p; }
void __atomic_store_4(volatile void *p, u32 v, int m) { (void)m; *(volatile u32 *)p = v; }

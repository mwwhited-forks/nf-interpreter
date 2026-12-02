// NetMicro, MIT licence. Tahoe-II (ARM920T, FreeRTOS) lwIP options: target overrides, then the shared FreeRTOS set.
#ifndef TAHOE_LWIPOPTS_H
#define TAHOE_LWIPOPTS_H

// FreeRTOSConfig.h has configMAX_PRIORITIES 5 (0..4): keep lwIP threads below the CLR/timer priorities.
#define TCPIP_THREAD_PRIO 3
#define DEFAULT_THREAD_PRIO 2
#define TCPIP_THREAD_STACKSIZE 2048

// ENC28J60 hardware has no checksum offload
#define CHECKSUM_GEN_IP 1
#define CHECKSUM_GEN_UDP 1
#define CHECKSUM_GEN_TCP 1
#define CHECKSUM_CHECK_IP 1
#define CHECKSUM_CHECK_UDP 1
#define CHECKSUM_CHECK_TCP 1

// 8 MB SDRAM: generous pools
#define MEM_SIZE (64 * 1024)
#define LWIP_STATS 1
#define PBUF_POOL_SIZE 24
#define PBUF_POOL_BUFSIZE 640
// lwIP's computed default (7 here) ran out once TCP sockets were active; the assert then parked the CPU until the watchdog fired (bug 0009)
#define MEMP_NUM_SYS_TIMEOUT 24

// no libc rand(): xorshift seeded in nf_lwipthread.c; assert parks the CPU (ARMv4T has no BKPT)
#include <stdint.h>
uint32_t Tahoe_LwipRand(void);
#define LWIP_RAND() Tahoe_LwipRand()
#define LWIP_PLATFORM_ASSERT(x) Tahoe_LwipAssert(x)
void Tahoe_LwipAssert(const char *msg);
// the shared FreeRTOS lwIP arch code asks the Cortex-M IPSR whether it is in an interrupt
long xPortIsInsideInterrupt(void);
#define __get_IPSR() xPortIsInsideInterrupt()

#include "../_common/include/lwipopts.h"
#endif

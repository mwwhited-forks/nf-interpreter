//
// NetMicro, MIT licence (original work). Tahoe-II lwIP start-up: ENC28J60 init, tcpip thread, netif, DHCP.
// Replaces the NXP i.MX RT version of nf_lwipthread.c for this target.
//
#include "lwip/opt.h"
#include "nf_lwipthread.h"

#include "lwip/netif.h"
#include "lwip/sys.h"
#include "lwip/arch.h"
#include "lwip/api.h"
#include "lwip/tcpip.h"
#include "lwip/ip.h"
#include "lwip/netifapi.h"
#include "lwip/dhcp.h"
#include "netif/etharp.h"

#include "FreeRTOS.h"
#include "task.h"

#include "tahoe_spi1.h"
#include "tahoe_enc28j60.h"
#include "ethernetif.h"

static struct netif thisif;

struct netif *nf_getNetif()
{
    return &thisif;
}

static void tcpIpInitDone(void *arg)
{
    sys_sem_t *initDone = arg;
    sys_sem_signal(initDone);
}

void lwIPInit(const lwipthread_opts_t *opts)
{
    ip4_addr_t ipaddr, netmask, gw;

    g_tahoeNet.stage = 1;
    ethernetif_set_mac(opts->macaddress);
    Tahoe_Spi1_Init();
    int rev = Enc28j60_Init(opts->macaddress);
    g_tahoeNet.erevid = (uint32_t)rev;
    if (rev == 0)
    {
        // no chip on the bus: leave networking down, the CLR keeps running
        g_tahoeNet.stage = 2;
        return;
    }
    g_tahoeNet.stage = 3;

    sys_sem_t initDone;
    sys_sem_new(&initDone, 0);
    tcpip_init(tcpIpInitDone, &initDone);
    sys_sem_wait(&initDone);
    sys_sem_free(&initDone);

    ipaddr.addr = opts->address;
    netmask.addr = opts->netmask;
    gw.addr = opts->gateway;

    netifapi_netif_add(&thisif, &ipaddr, &netmask, &gw, NULL, ethernetif_init, tcpip_input);
#if LWIP_NETIF_HOSTNAME
    if (opts->ourHostName != NULL)
    {
        thisif.hostname = opts->ourHostName;
    }
#endif
    netifapi_netif_set_default(&thisif);
    netifapi_netif_set_up(&thisif);
    g_tahoeNet.stage = 4;

#if LWIP_DHCP
    if (opts->addrMode == NET_ADDRESS_DHCP)
    {
        netifapi_dhcp_start(&thisif);
        g_tahoeNet.stage = 5;
    }
#endif
}

// lwIP support: random numbers (DHCP xid, ports) and the assert hook.
volatile const char *g_tahoeLwipAssert;

void Tahoe_LwipAssert(const char *msg)
{
    g_tahoeLwipAssert = msg;
    taskDISABLE_INTERRUPTS();
    for (;;)
    {
    }
}

uint32_t Tahoe_LwipRand(void)
{
    static uint32_t x;
    if (x == 0)
    {
        x = 0x2545F491u ^ (uint32_t)xTaskGetTickCount() * 2654435761u;
        for (int i = 0; i < 6; i++)
        {
            x = x * 31u + g_tahoeNet.mac[i];
        }
        if (x == 0)
        {
            x = 1;
        }
    }
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
}

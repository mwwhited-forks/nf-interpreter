//
// NetMicro, MIT licence (original work). lwIP netif for the Tahoe-II ENC28J60 (SPI1, polled INT).
// Structure follows the lwIP "ethernetif" skeleton idea; no code from the NXP/lwIP skeleton.
//
#include <string.h>
#include "lwip/opt.h"
#include "lwip/def.h"
#include "lwip/mem.h"
#include "lwip/pbuf.h"
#include "lwip/stats.h"
#include "lwip/snmp.h"
#include "lwip/netif.h"
#include "lwip/netifapi.h"
#include "lwip/etharp.h"
#include "lwip/dhcp.h"
#include "lwip/dns.h"
#include "netif/ethernet.h"

#include "FreeRTOS.h"
#include "task.h"

#include "tahoe_spi1.h"
#include "tahoe_enc28j60.h"
#include "ethernetif.h"

#define IFNAME0 'e'
#define IFNAME1 'n'
#define ETH_MAX_FRAME 1518

volatile tahoe_net_status_t g_tahoeNet = {.magic = 0x4E454854 /* "THEN" */};

static struct netif *s_netif;
static uint8_t s_mac[6];

static err_t low_level_output(struct netif *netif, struct pbuf *p)
{
    (void)netif;
    if (p->tot_len > ETH_MAX_FRAME)
    {
        return ERR_BUF;
    }
    Enc28j60_TxBegin();
    for (struct pbuf *q = p; q != NULL; q = q->next)
    {
        Enc28j60_TxWrite((const uint8_t *)q->payload, q->len);
    }
    if (Enc28j60_TxCommit(p->tot_len) != 0)
    {
        return ERR_IF;
    }
    return ERR_OK;
}

// Read one pending frame into a pbuf chain, or discard it when no buffers are free.
static struct pbuf *low_level_input(void)
{
    int len = Enc28j60_RxBegin();
    if (len == 0)
    {
        return NULL;
    }
    if (len < 0)
    {
        Enc28j60_RxEnd();
        return NULL;
    }
    struct pbuf *p = pbuf_alloc(PBUF_RAW, (u16_t)len, PBUF_POOL);
    if (p == NULL)
    {
        g_tahoeNet.rxDropped++;
        Enc28j60_RxRead(NULL, len);
    }
    else
    {
        for (struct pbuf *q = p; q != NULL; q = q->next)
        {
            Enc28j60_RxRead((uint8_t *)q->payload, q->len);
        }
    }
    Enc28j60_RxEnd();
    return p;
}

static void update_status(struct netif *netif)
{
    g_tahoeNet.ip = ip4_addr_get_u32(netif_ip4_addr(netif));
    g_tahoeNet.mask = ip4_addr_get_u32(netif_ip4_netmask(netif));
    g_tahoeNet.gw = ip4_addr_get_u32(netif_ip4_gw(netif));
    const ip_addr_t *dns = dns_getserver(0);
    g_tahoeNet.dns = dns ? ip4_addr_get_u32(ip_2_ip4(dns)) : 0;
    struct dhcp *d = netif_dhcp_data(netif);
    g_tahoeNet.dhcpState = d ? d->state : 0xFF;
    g_tahoeNet.icmpRecv = lwip_stats.icmp.recv;
    g_tahoeNet.icmpXmit = lwip_stats.icmp.xmit;
    g_tahoeNet.arpRecv = lwip_stats.etharp.recv;
    g_tahoeNet.arpXmit = lwip_stats.etharp.xmit;
    g_tahoeNet.udpRecv = lwip_stats.udp.recv;
    g_tahoeNet.udpXmit = lwip_stats.udp.xmit;
    g_tahoeNet.tcpRecv = lwip_stats.tcp.recv;
    g_tahoeNet.tcpXmit = lwip_stats.tcp.xmit;
    g_tahoeNet.rxFrames = g_enc28j60.rxFrames;
    g_tahoeNet.txFrames = g_enc28j60.txFrames;
    g_tahoeNet.leaseSec = d && d->state == 10 /* DHCP_STATE_BOUND */ ? d->offered_t0_lease : 0;
}

static void rx_task(void *arg)
{
    struct netif *netif = (struct netif *)arg;
    uint32_t tick = 0;
    int link = 0;
    uint32_t firstLease = 0;
    for (;;)
    {
        // INT (PD8) follows pending packets; also look every 50 ms in case an edge was missed.
        if (Enc28j60_IntAsserted() || (tick % 50) == 0)
        {
            struct pbuf *p;
            while ((p = low_level_input()) != NULL)
            {
                if (netif->input(p, netif) != ERR_OK)
                {
                    pbuf_free(p);
                }
            }
        }
        if ((tick % 1000) == 0)
        {
            int up = Enc28j60_LinkUp();
            if (up && !link)
            {
                link = 1;
                netifapi_netif_set_link_up(netif);
            }
            else if (!up && link)
            {
                link = 0;
                netifapi_netif_set_link_down(netif);
            }
            g_tahoeNet.link = up;
            update_status(netif);
            if (g_tahoeNet.ip != 0 && firstLease == 0)
            {
                firstLease = tick ? tick : 1;
            }
            if (g_tahoeNet.releaseAfterS && firstLease && !g_tahoeNet.released &&
                (tick - firstLease) / 1000 >= g_tahoeNet.releaseAfterS)
            {
                g_tahoeNet.command = TAHOE_NET_CMD_RELEASE;
            }
            if (g_tahoeNet.command == TAHOE_NET_CMD_RELEASE)
            {
                g_tahoeNet.command = 0;
                netifapi_dhcp_release(netif);
                netifapi_dhcp_stop(netif);
                g_tahoeNet.released++;
            }
        }
        tick++;
        vTaskDelay(1);
    }
}

err_t ethernetif_init(struct netif *netif)
{
    LWIP_ASSERT("netif != NULL", (netif != NULL));
    s_netif = netif;
#if LWIP_NETIF_HOSTNAME
    // hostname is set by the caller before netif_add through netif->hostname after init, see lwIPInit
    netif->hostname = "tahoe2";
#endif
    netif->name[0] = IFNAME0;
    netif->name[1] = IFNAME1;
    netif->output = etharp_output;
    netif->linkoutput = low_level_output;
    netif->mtu = 1500;
    netif->hwaddr_len = ETH_HWADDR_LEN;
    memcpy(netif->hwaddr, s_mac, 6);
    netif->flags = NETIF_FLAG_BROADCAST | NETIF_FLAG_ETHARP | NETIF_FLAG_IGMP;
#if LWIP_IPV6
    netif->output_ip6 = ethip6_output;
#endif
    if (xTaskCreate(rx_task, "enc28j60", 512, netif, 3, NULL) != pdPASS)
    {
        return ERR_MEM;
    }
    return ERR_OK;
}

void ethernetif_set_mac(const uint8_t mac[6])
{
    memcpy(s_mac, mac, 6);
    for (int i = 0; i < 6; i++)
    {
        g_tahoeNet.mac[i] = mac[i];
    }
}

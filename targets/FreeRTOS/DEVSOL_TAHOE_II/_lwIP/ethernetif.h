// NetMicro, MIT licence. Tahoe-II ENC28J60 lwIP netif and the bench status block.
#ifndef TAHOE_ETHERNETIF_H
#define TAHOE_ETHERNETIF_H
#include <stdint.h>
#include "lwip/err.h"
#include "lwip/netif.h"

#ifdef __cplusplus
extern "C"
{
#endif
    // JTAG-readable network status (symbol g_tahoeNet). Addresses are in network byte order as lwIP stores them.
    typedef struct
    {
        uint32_t magic;       // "THEN"
        uint32_t stage;       // 1 started, 2 chip init failed, 3 chip ok, 4 netif up, 5 DHCP started
        uint32_t erevid;
        uint32_t link;
        uint32_t ip, mask, gw, dns;
        uint32_t dhcpState;   // lwIP DHCP_STATE_*: 0 off, 1 requesting, 2 init, 3 rebooting, 4 rebinding, 5 renewing, 6 selecting, 7 informing, 8 checking, 9 permanent, 10 bound, 12 backing off, 13 off
        uint32_t leaseSec;
        uint32_t rxFrames, txFrames, rxDropped;
        uint32_t icmpRecv, icmpXmit, arpRecv, arpXmit, udpRecv, udpXmit, tcpRecv, tcpXmit;
        uint32_t command;     // write TAHOE_NET_CMD_RELEASE over JTAG: DHCPRELEASE and stop
        uint32_t released;
        uint32_t releaseAfterS; // bounded test: release this many seconds after the first lease (0 = never)
        uint8_t mac[8];
        uint32_t sockTest[8]; // reserved for socket test results
    } tahoe_net_status_t;
#define TAHOE_NET_CMD_RELEASE 1
    extern volatile tahoe_net_status_t g_tahoeNet;

    err_t ethernetif_init(struct netif *netif);
    void ethernetif_set_mac(const uint8_t mac[6]);
#ifdef __cplusplus
}
#endif
#endif

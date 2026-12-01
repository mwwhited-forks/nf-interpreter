//
// NetMicro, MIT licence. Wire Protocol transport over the Tahoe-II UART1 (polled).
//
#include "FreeRTOS.h"
#include "task.h"
#include <nanoHAL_v2.h>
#include <WireProtocol.h>
#include <WireProtocol_Message.h>
#include <WireProtocol_HAL_Interface.h>
#include "board_uart.h"
#include "board_usb.h"

volatile uint32_t g_wpRxCount, g_wpTxCount, g_wpTxMsgs;
volatile uint8_t g_wpRxLog[128];

bool WP_Initialise()
{
    BoardUart_Init(115200);
    BoardUart_EnableRxIrq();
    return true;
}

/* USB is the debug port; the DE9 (UART1) is left free for application data. Until a USB host has sent something (or
 * while the cable is suspended or unplugged) the UART carries the wire protocol, so recovery over COM19 still works.
 * Once USB has spoken, the UART is no longer read here, so two hosts cannot interleave into one parser. */
static int wp_try_get(void)
{
    int c = BoardUsb_TryGetByte();
    if (c < 0 && !BoardUsb_Active())
    {
        c = BoardUart_TryGetByte();
    }
    return c;
}

void WP_ReceiveBytes(uint8_t **ptr, uint32_t *size)
{
    // Called with the number of bytes still wanted; consume what is waiting, return when none is
    // left. The receiver thread calls again, so yield for a tick when the FIFO is empty.
    while (*size)
    {
        int c = wp_try_get();
        if (c < 0)
        {
            vTaskDelay(1);
            return;
        }
        g_wpRxLog[g_wpRxCount & 127] = (uint8_t)c;
        g_wpRxCount++;
        **ptr = (uint8_t)c;
        (*ptr)++;
        (*size)--;
    }
}

uint8_t WP_TransmitMessage(WP_Message *message)
{
    g_wpTxMsgs++;
    // Reply on USB once the host has talked over it, else on the UART.
    void (*put)(uint8_t) = BoardUsb_Active() ? BoardUsb_PutByte : BoardUart_PutByte;
    const uint8_t *p = (const uint8_t *)&message->m_header;
    for (uint32_t i = 0; i < sizeof(message->m_header); i++)
    {
        put(p[i]);
    }
    if (message->m_header.m_size && message->m_payload)
    {
        for (uint32_t i = 0; i < message->m_header.m_size; i++)
        {
            put(message->m_payload[i]);
        }
    }
    return true;
}

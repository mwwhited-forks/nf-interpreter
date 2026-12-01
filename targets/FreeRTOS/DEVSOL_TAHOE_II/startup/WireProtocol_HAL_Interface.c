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

/* USB is the preferred debug port. UART1 (DE9, COM1) carries the wire protocol only until USB has spoken, and only if
 * the application has not opened COM1 (BoardUart_TryGetByte returns nothing while the application owns it). The
 * debugger latches UART1 when it sees the NFPKTV1 or NFDBGV1 marker there first; after that COM1 cannot be opened by managed
 * code until reset. UART2 (XBee, COM2) is never a debug link. */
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
    // Reply on USB once the host has talked over it, else on the UART. If the application owns UART1 and USB is not
    // active there is no debug link, so the reply is dropped rather than written into the application's data.
    void (*put)(uint8_t);
    if (BoardUsb_Active())
    {
        put = BoardUsb_PutByte;
    }
    else if (BoardUart_Owner() != BOARD_UART_APP)
    {
        put = BoardUart_PutByte;
    }
    else
    {
        return true;
    }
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

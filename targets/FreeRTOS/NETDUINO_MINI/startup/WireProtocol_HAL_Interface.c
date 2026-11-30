//
// NetMicro, MIT licence. Wire Protocol transport over the Netduino Mini DBGU (polled, 115200 8N1).
//
#include "FreeRTOS.h"
#include "task.h"
#include <nanoHAL_v2.h>
#include <WireProtocol.h>
#include <WireProtocol_Message.h>
#include <WireProtocol_HAL_Interface.h>
#include "board_uart.h"

bool WP_Initialise()
{
    BoardUart_Init(115200);
    return true;
}

void WP_ReceiveBytes(uint8_t **ptr, uint32_t *size)
{
    // Called with the number of bytes still wanted; consume what is waiting, return when none is
    // left. The receiver thread calls again, so yield for a tick when the receiver is empty.
    while (*size)
    {
        int c = BoardUart_TryGetByte();
        if (c < 0)
        {
            vTaskDelay(1);
            return;
        }
        **ptr = (uint8_t)c;
        (*ptr)++;
        (*size)--;
    }
}

uint8_t WP_TransmitMessage(WP_Message *message)
{
    const uint8_t *p = (const uint8_t *)&message->m_header;
    for (uint32_t i = 0; i < sizeof(message->m_header); i++)
    {
        BoardUart_PutByte(p[i]);
    }
    if (message->m_header.m_size && message->m_payload)
    {
        for (uint32_t i = 0; i < message->m_header.m_size; i++)
        {
            BoardUart_PutByte(message->m_payload[i]);
        }
    }
    return true;
}

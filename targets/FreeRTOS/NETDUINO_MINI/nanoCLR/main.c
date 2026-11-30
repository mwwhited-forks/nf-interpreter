//
// Copyright (c) NetMicro contributors. MIT licence.
// Netduino Mini nanoCLR entry point: DBGU wire protocol receiver and the CLR startup thread.
// Stack depths are in 32-bit words (see docs/designs/netduino-mini/ram-budget.md).
//
#include "FreeRTOS.h"
#include "task.h"
#include <nanoHAL_v2.h>
#include <WireProtocol_ReceiverThread.h>
#include <nanoCLR_Application.h>
#include "CLR_Startup_Thread.h"
#include "board_uart.h"

#define RECEIVER_STACK_WORDS 256
#define CLR_STACK_WORDS      1024

int main(void)
{
    BoardUart_Init(115200);

    xTaskCreate(ReceiverThread, "WP", RECEIVER_STACK_WORDS, NULL, configMAX_PRIORITIES - 1, NULL);
    xTaskCreate(CLRStartupThread, "CLR", CLR_STACK_WORDS, NULL, configMAX_PRIORITIES - 2, NULL);

    vTaskStartScheduler();

    for (;;)
    {
    }
    return 0;
}

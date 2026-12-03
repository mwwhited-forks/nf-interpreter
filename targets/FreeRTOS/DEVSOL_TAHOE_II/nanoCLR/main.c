//
// Copyright (c) NetMicro contributors. MIT licence.
// Tahoe-II nanoCLR entry point: UART wire protocol receiver and the CLR startup thread.
//
#include "FreeRTOS.h"
#include "task.h"
#include <nanoHAL_v2.h>
#include <WireProtocol_ReceiverThread.h>
#include <nanoCLR_Application.h>
#include "CLR_Startup_Thread.h"
#include "board_uart.h"
#include "board_usb.h"

int main(void)
{
    InitBootClipboard();
    BoardUart_Init(115200);
    BoardUart_EnableRxIrq();

    BoardUsb_Init();
    xTaskCreate(ReceiverThread, "ReceiverThread", 2048, NULL, configMAX_PRIORITIES - 1, NULL);
    xTaskCreate(CLRStartupThread, "CLRStartupThread", 8192, NULL, configMAX_PRIORITIES - 2, NULL);

    vTaskStartScheduler();

    for (;;)
    {
    }
    return 0;
}

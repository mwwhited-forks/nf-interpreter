//
// Copyright (c) NetMicro contributors. MIT licence.
// Tahoe-II nanoBooter entry point (placeholder: brings up the UART and parks).
//
#include "board_uart.h"

int main(void)
{
    BoardUart_Init(115200);
    for (;;)
    {
    }
}

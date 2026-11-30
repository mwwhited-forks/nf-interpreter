// NetMicro, MIT licence. Tahoe-II USB device (CDC ACM serial), polled by a FreeRTOS task.
#ifndef BOARD_USB_H
#define BOARD_USB_H
#ifdef __cplusplus
extern "C" {
#endif
void BoardUsb_Init(void);            // after the scheduler is created; starts the USB task
int BoardUsb_Active(void);           // non-zero once the host has sent data
int BoardUsb_TryGetByte(void);       // -1 when empty
void BoardUsb_PutByte(unsigned char b);
#ifdef __cplusplus
}
#endif
#endif

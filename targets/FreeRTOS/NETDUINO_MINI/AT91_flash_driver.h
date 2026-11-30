// NetMicro, MIT licence.
#ifndef AT91_FLASH_DRIVER_H
#define AT91_FLASH_DRIVER_H
#include <nanoPAL_BlockStorage.h>
#ifdef __cplusplus
extern "C" {
#endif
bool AT91Flash_Write(void *, ByteAddress startAddress, unsigned int numBytes, unsigned char *buffer, bool readModifyWrite);
bool AT91Flash_EraseBlock(void *, ByteAddress address);
bool AT91Flash_IsBlockErased(void *, ByteAddress blockStartAddress, unsigned int length);
#ifdef __cplusplus
}
#endif
#endif

// NetMicro, MIT licence.
#ifndef INTEL28F_DRIVER_H
#define INTEL28F_DRIVER_H
#include <nanoPAL_BlockStorage.h>
#ifdef __cplusplus
extern "C" {
#endif
bool Intel28F_Write(void *, ByteAddress startAddress, unsigned int numBytes, unsigned char *buffer, bool readModifyWrite);
bool Intel28F_EraseBlock(void *, ByteAddress address);
bool Intel28F_IsBlockErased(void *, ByteAddress blockStartAddress, unsigned int length);
#ifdef __cplusplus
}
#endif
#endif

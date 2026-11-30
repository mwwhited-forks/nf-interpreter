//
// NetMicro, MIT licence.
//
#ifndef TARGET_BLOCKSTORAGE_AT91_H
#define TARGET_BLOCKSTORAGE_AT91_H
#include <nanoPAL_BlockStorage.h>
#ifdef __cplusplus
extern "C" {
#endif
extern IBlockStorageDevice AT91Flash_BlockStorageInterface;
extern BlockStorageDevice Device_BlockStorage;
extern MEMORY_MAPPED_NOR_BLOCK_CONFIG Device_BlockStorageConfig;
#ifdef __cplusplus
}
#endif
#endif

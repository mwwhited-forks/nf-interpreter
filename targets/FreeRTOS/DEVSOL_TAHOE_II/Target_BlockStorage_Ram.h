//
// NetMicro, MIT licence.
//
#ifndef TARGET_BLOCKSTORAGE_RAM_H
#define TARGET_BLOCKSTORAGE_RAM_H
#include <nanoPAL_BlockStorage.h>
#ifdef __cplusplus
extern "C" {
#endif
extern IBlockStorageDevice Ram_BlockStorageInterface;
extern BlockStorageDevice Ram_BlockStorage;
extern MEMORY_MAPPED_NOR_BLOCK_CONFIG Ram_BlockStorageConfig;
#ifdef __cplusplus
}
#endif
#endif

#ifndef STUB_TEST_IPC_TYPES_H
#define STUB_TEST_IPC_TYPES_H

/* Fallback for Linux API trees with the types in ipc-shm.h. A BSP-supplied
 * ipc-types.h takes precedence. This bridge targets the C1 0.9.0 EB output. */
#include <stddef.h>
#include <stdint.h>
#include <ipc-shm.h>

typedef uint8_t uint8;
#define IPC_TYPES_VENDOR_ID 206
#define IPC_TYPES_AR_RELEASE_MAJOR_VERSION 4
#define IPC_TYPES_AR_RELEASE_MINOR_VERSION 4
#define IPC_TYPES_AR_RELEASE_REVISION_VERSION 0
#define IPC_TYPES_SW_MAJOR_VERSION 0
#define IPC_TYPES_SW_MINOR_VERSION 9
#define IPC_TYPES_SW_PATCH_VERSION 0
#endif

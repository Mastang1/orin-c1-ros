/* WSL declarations for the Linux IPCS user API. No hardware implementation. */
#ifndef IPC_SHM_H
#define IPC_SHM_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IPC_IRQ_NONE (-1)
#define IPC_SHM_MAX_INSTANCES 4u
#define IPC_SHM_MAX_CHANNELS 8
#define IPC_SHM_MAX_POOLS 4

enum IPCS_SHM_CHANNEL_TYPE_E { IPC_SHM_MANAGED, IPC_SHM_UNMANAGED };
enum IPCS_SHM_CORE_TYPE_E { IPC_CORE_DEFAULT, IPC_CORE_A53, IPC_CORE_M7 };
enum IPCS_SHM_CORE_INDEX_E {
    IPC_CORE_INDEX_0 = 1,  IPC_CORE_INDEX_1 = 2,
    IPC_CORE_INDEX_2 = 4,  IPC_CORE_INDEX_3 = 8,
    IPC_CORE_INDEX_4 = 16, IPC_CORE_INDEX_5 = 32,
    IPC_CORE_INDEX_6 = 64, IPC_CORE_INDEX_7 = 128
};

struct IPCS_SHM_POOL_CFG_TYPE {
    uint16_t num_bufs;
    uint32_t buf_size;
};

struct IPCS_SHM_MANAGED_CFG_TYPE {
    int num_pools;
    struct IPCS_SHM_POOL_CFG_TYPE *pools;
    void (*rx_cb)(void *, uint8_t, int, void *, size_t);
    void *cb_arg;
};

struct IPCS_SHM_UNMANAGED_CFG_TYPE {
    uint32_t size;
    void (*rx_cb)(void *, uint8_t, int, void *);
    void *cb_arg;
};

struct IPCS_SHM_CHANNEL_CFG_TYPE {
    enum IPCS_SHM_CHANNEL_TYPE_E type;
    union {
        struct IPCS_SHM_MANAGED_CFG_TYPE managed;
        struct IPCS_SHM_UNMANAGED_CFG_TYPE unmanaged;
    } ch;
};

struct IPCS_SHM_LOCAL_CORE_TYPE {
    enum IPCS_SHM_CORE_TYPE_E type;
    enum IPCS_SHM_CORE_INDEX_E index;
    uint32_t trusted;
};

struct IPCS_SHM_REMOTE_CORE_TYPE {
    enum IPCS_SHM_CORE_TYPE_E type;
    enum IPCS_SHM_CORE_INDEX_E index;
};

struct IPCS_SHM_CFG_TYPE {
    uintptr_t local_shm_addr, remote_shm_addr;
    uint32_t shm_size;
    int inter_core_tx_irq, inter_core_rx_irq;
    struct IPCS_SHM_LOCAL_CORE_TYPE local_core;
    struct IPCS_SHM_REMOTE_CORE_TYPE remote_core;
    int num_channels;
    struct IPCS_SHM_CHANNEL_CFG_TYPE *channels;
};

struct IPCS_SHM_INSTANCES_CFG_TYPE {
    uint8_t num_instances;
    struct IPCS_SHM_CFG_TYPE *shm_cfg;
};

int ipcsShmInit(const struct IPCS_SHM_INSTANCES_CFG_TYPE *cfg);
void ipcsShmFree(void);
int ipcsShmIsRemoteReady(uint8_t instance);
void *ipcsShmAcquireBuf(uint8_t instance, int channel, size_t size);
int ipcsShmTx(uint8_t instance, int channel, void *buf, size_t size);
int ipcsShmReleaseBuf(uint8_t instance, int channel, const void *buf);
void *ipcsShmUnmanagedAcquire(uint8_t instance, int channel);
int ipcsShmUnmanagedTx(uint8_t instance, int channel);
int ipcsShmPollChannels(uint8_t instance);

#ifdef __cplusplus
}
#endif
#endif

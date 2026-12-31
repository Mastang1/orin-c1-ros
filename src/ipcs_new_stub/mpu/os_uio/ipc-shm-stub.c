/* One caller, one scratch buffer. Optional synchronous callback for local tests. */
#include "ipc-shm.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct IPCS_SHM_INSTANCES_CFG_TYPE *config;
static unsigned char scratch[4096];
static unsigned char received[sizeof scratch];
static int loopback;
static int rx_pending;

int ipcsShmInit(const struct IPCS_SHM_INSTANCES_CFG_TYPE *cfg)
{
    if (!cfg || !cfg->shm_cfg || !cfg->num_instances)
        return -EINVAL;
    config = cfg;
    const char *value = getenv("IPCS_STUB_LOOPBACK");
    loopback = value && strcmp(value, "1") == 0;
    printf("[stub] ipcsShmInit instances=%u loopback=%d\n", cfg->num_instances, loopback);
    return 0;
}

void ipcsShmFree(void)
{
    config = NULL;
    puts("[stub] ipcsShmFree");
}

int ipcsShmIsRemoteReady(uint8_t instance)
{
    return config && instance < config->num_instances ? 0 : -EINVAL;
}

static const struct IPCS_SHM_CHANNEL_CFG_TYPE *lookup(uint8_t instance, int id,
                                                     enum IPCS_SHM_CHANNEL_TYPE_E type)
{
    if (ipcsShmIsRemoteReady(instance) || id < 0)
        return NULL;
    const struct IPCS_SHM_CFG_TYPE *cfg = &config->shm_cfg[instance];
    if (id >= cfg->num_channels || cfg->channels[id].type != type)
        return NULL;
    return &cfg->channels[id];
}

void *ipcsShmAcquireBuf(uint8_t instance, int id, size_t size)
{
    const struct IPCS_SHM_CHANNEL_CFG_TYPE *c = lookup(instance, id, IPC_SHM_MANAGED);
    if (!c || !size || size > sizeof scratch)
        return NULL;
    const struct IPCS_SHM_MANAGED_CFG_TYPE *m = &c->ch.managed;
    return m->num_pools && size <= m->pools[m->num_pools - 1].buf_size ? scratch : NULL;
}

int ipcsShmTx(uint8_t instance, int id, void *buf, size_t size)
{
    const struct IPCS_SHM_CHANNEL_CFG_TYPE *c = lookup(instance, id, IPC_SHM_MANAGED);
    if (!c || buf != scratch || !size || size > sizeof scratch)
        return -EINVAL;
    printf("[stub] ipcsShmTx instance=%u channel=%d size=%zu\n", instance, id, size);
    if (loopback) {
        memcpy(received, buf, size);
        rx_pending = 1;
        c->ch.managed.rx_cb(c->ch.managed.cb_arg, instance, id, received, size);
        if (rx_pending)
            return -EBUSY;
    }
    return 0;
}

int ipcsShmReleaseBuf(uint8_t instance, int id, const void *buf)
{
    if (!lookup(instance, id, IPC_SHM_MANAGED) || buf != received || !rx_pending)
        return -EINVAL;
    rx_pending = 0;
    puts("[stub] ipcsShmReleaseBuf");
    return 0;
}

void *ipcsShmUnmanagedAcquire(uint8_t instance, int id)
{
    const struct IPCS_SHM_CHANNEL_CFG_TYPE *c = lookup(instance, id, IPC_SHM_UNMANAGED);
    return c && c->ch.unmanaged.size <= sizeof scratch ? scratch : NULL;
}

int ipcsShmUnmanagedTx(uint8_t instance, int id)
{
    const struct IPCS_SHM_CHANNEL_CFG_TYPE *c = lookup(instance, id, IPC_SHM_UNMANAGED);
    if (!c || c->ch.unmanaged.size > sizeof scratch)
        return -EINVAL;
    printf("[stub] ipcsShmUnmanagedTx instance=%u channel=%d\n", instance, id);
    if (loopback)
        c->ch.unmanaged.rx_cb(c->ch.unmanaged.cb_arg, instance, id, scratch);
    return 0;
}

int ipcsShmPollChannels(uint8_t instance)
{
    if (ipcsShmIsRemoteReady(instance))
        return -EINVAL;
    return config->shm_cfg[instance].inter_core_rx_irq == IPC_IRQ_NONE ? 0 : -EOPNOTSUPP;
}

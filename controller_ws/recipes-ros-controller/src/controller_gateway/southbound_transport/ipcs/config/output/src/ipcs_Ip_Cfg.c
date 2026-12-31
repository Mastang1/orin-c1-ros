/*==============================================================================
*   Project              : Ipcs
*   Platform             : CORTEXM
*   Peripheral           : none
*   Dependencies         : 
*
*   Autosar Version      : 4.4.0
*   Autosar Revision     : ASR_REL_4_4_REV_0000
*   Autosar Conf.Variant :
*   SW Version           : 0.9.0
*   Build Version        : C1_MCD_0_9_0_D2605_ASR_REL_4_4_REV_0000_20260501
*
*   Copyright 2023-2026 Star-Gather
*   All Rights Reserved.
*
*   Star-Gather Confidential. This software is owned or controlled by Star-Gather and may only be 
*   used strictly in accordance with the applicable license terms.  By expressly 
*   accepting such terms or by downloading, installing, activating and/or otherwise 
*   using the software, you are agreeing that you have read, and that you agree to 
*   comply with and are bound by, such license terms.  If you do not agree to be 
*   bound by the applicable license terms, then you may not retain, install,
*   activate or otherwise use the software.
==============================================================================*/
#if defined(__cplusplus)
extern "C"{
#endif

#include "ipc-types.h"
#include "ipcs_Ip_Cfg.h"

/**
 * SOURCE FILE VERSION INFORMATION
 */
#define IPCS_IP_CFG_VENDOR_ID_C                    206
#define IPCS_IP_CFG_MODULE_ID_C                    255
#define IPCS_IP_CFG_AR_RELEASE_MAJOR_VERSION_C     4
#define IPCS_IP_CFG_AR_RELEASE_MINOR_VERSION_C     4
#define IPCS_IP_CFG_AR_RELEASE_REVISION_VERSION_C  0
#define IPCS_IP_CFG_SW_MAJOR_VERSION_C             0
#define IPCS_IP_CFG_SW_MINOR_VERSION_C             9
#define IPCS_IP_CFG_SW_PATCH_VERSION_C             0

/**
 * FILE VERSION CHECKS
 */
#if (IPCS_IP_CFG_VENDOR_ID_C != IPC_TYPES_VENDOR_ID)
	#error "ipcs_Ip_Cfg.c and ipc-types.h have different vendor ids"
#endif
#if ((IPCS_IP_CFG_AR_RELEASE_MAJOR_VERSION_C != IPC_TYPES_AR_RELEASE_MAJOR_VERSION) || \
	(IPCS_IP_CFG_AR_RELEASE_MINOR_VERSION_C != IPC_TYPES_AR_RELEASE_MINOR_VERSION) || \
	(IPCS_IP_CFG_AR_RELEASE_REVISION_VERSION_C != IPC_TYPES_AR_RELEASE_REVISION_VERSION))
#error "AutoSar Version Numbers of ipcs_Ip_Cfg.c and ipc-types.h are different"
#endif
#if ((IPCS_IP_CFG_SW_MAJOR_VERSION_C != IPC_TYPES_SW_MAJOR_VERSION) || \
	(IPCS_IP_CFG_SW_MINOR_VERSION_C != IPC_TYPES_SW_MINOR_VERSION) || \
	(IPCS_IP_CFG_SW_PATCH_VERSION_C != IPC_TYPES_SW_PATCH_VERSION))
#error "Software Version Numbers of ipcs_Ip_Cfg.c and ipc-types.h are different"
#endif

#if (IPCS_IP_CFG_VENDOR_ID_C != IPCS_IP_CFG_VENDOR_ID)
	#error "ipcs_Ip_Cfg.c and ipcs_Ip_Cfg.h have different vendor ids"
#endif
#if ((IPCS_IP_CFG_AR_RELEASE_MAJOR_VERSION_C != IPCS_IP_CFG_AR_RELEASE_MAJOR_VERSION) || \
	(IPCS_IP_CFG_AR_RELEASE_MINOR_VERSION_C != IPCS_IP_CFG_AR_RELEASE_MINOR_VERSION) || \
	(IPCS_IP_CFG_AR_RELEASE_REVISION_VERSION_C != IPCS_IP_CFG_AR_RELEASE_REVISION_VERSION))
#error "AutoSar Version Numbers of ipcs_Ip_Cfg.c and ipcs_Ip_Cfg.h are different"
#endif
#if ((IPCS_IP_CFG_SW_MAJOR_VERSION_C != IPCS_IP_CFG_SW_MAJOR_VERSION) || \
	(IPCS_IP_CFG_SW_MINOR_VERSION_C != IPCS_IP_CFG_SW_MINOR_VERSION) || \
	(IPCS_IP_CFG_SW_PATCH_VERSION_C != IPCS_IP_CFG_SW_PATCH_VERSION))
#error "Software Version Numbers of ipcs_Ip_Cfg.c and ipcs_Ip_Cfg.h are different"
#endif

/*  Buffer pools are sorted in ascending order according to buffer size.	*/

/* IpcsInstance_0  ManagedChannel_0 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_0_cfg_buf_pools0[3] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 256,
    .buf_size = 128,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 128,
    .buf_size = 512,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 192,
    .buf_size = 2048,
},

};

/* IpcsInstance_0  App_Channel01_1 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_0_cfg_buf_pools1[3] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 5,
    .buf_size = 16,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 5,
    .buf_size = 256,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 5,
    .buf_size = 4096,
},

};

/* IpcsInstance_0  MW_Channel_Hp01_2 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_0_cfg_buf_pools2[3] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 30,
    .buf_size = 64,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 10,
    .buf_size = 512,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 10,
    .buf_size = 1024,
},

};

/* IpcsInstance_0  MW_Channel_Lp02_3 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_0_cfg_buf_pools3[4] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 30,
    .buf_size = 64,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 30,
    .buf_size = 256,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 5,
    .buf_size = 1024,
},

/* IpcsBuffer_3 configuration */
{
    .num_bufs = 5,
    .buf_size = 4096,
},

};

/* IpcsInstance_1  App_Channel01_0 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_1_cfg_buf_pools0[3] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 5,
    .buf_size = 16,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 5,
    .buf_size = 256,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 5,
    .buf_size = 4096,
},

};

/* IpcsInstance_1  MW_Channel_Hp01_1 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_1_cfg_buf_pools1[3] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 30,
    .buf_size = 64,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 10,
    .buf_size = 512,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 10,
    .buf_size = 1024,
},

};

/* IpcsInstance_1  MW_Channel_Lp02_2 buffers configuration */
static struct IPCS_SHM_POOL_CFG_TYPE ipcs_ipcsinstance_1_cfg_buf_pools2[4] = {

/* IpcsBuffer_0 configuration */
{
    .num_bufs = 30,
    .buf_size = 64,
},

/* IpcsBuffer_1 configuration */
{
    .num_bufs = 30,
    .buf_size = 256,
},

/* IpcsBuffer_2 configuration */
{
    .num_bufs = 5,
    .buf_size = 1024,
},

/* IpcsBuffer_3 configuration */
{
    .num_bufs = 5,
    .buf_size = 4096,
},

};


static struct IPCS_SHM_CHANNEL_CFG_TYPE ipcs_cfg_channels0[5] = {
{
    .type = IPC_SHM_UNMANAGED,
    .ch = {
        .unmanaged = {
            .size = 256,
            .rx_cb = &sysTestUnmChanCb,
            .cb_arg = &sysTestUnmChanArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 3,
            .pools = ipcs_ipcsinstance_0_cfg_buf_pools0,
            .rx_cb = &demoIpcDataCb,
            .cb_arg = &demoIpcCbArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 3,
            .pools = ipcs_ipcsinstance_0_cfg_buf_pools1,
            .rx_cb = &sysTestMngChanCb,
            .cb_arg = &sysTestMngChanArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 3,
            .pools = ipcs_ipcsinstance_0_cfg_buf_pools2,
            .rx_cb = &sysTestMngChanCb,
            .cb_arg = &sysTestMngChanArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 4,
            .pools = ipcs_ipcsinstance_0_cfg_buf_pools3,
            .rx_cb = &sysTestMngChanCb,
            .cb_arg = &sysTestMngChanArg,
        },
    },
},
};

static struct IPCS_SHM_CHANNEL_CFG_TYPE ipcs_cfg_channels1[4] = {
{
    .type = IPC_SHM_UNMANAGED,
    .ch = {
        .unmanaged = {
            .size = 256,
            .rx_cb = &sysTestUnmChanCb,
            .cb_arg = &sysTestUnmChanArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 3,
            .pools = ipcs_ipcsinstance_1_cfg_buf_pools0,
            .rx_cb = &sysTestMngChanCb,
            .cb_arg = &sysTestMngChanArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 3,
            .pools = ipcs_ipcsinstance_1_cfg_buf_pools1,
            .rx_cb = &sysTestMngChanCb,
            .cb_arg = &sysTestMngChanArg,
        },
    },
},
{
    .type = IPC_SHM_MANAGED,
    .ch = {
        .managed = {
            .num_pools = 4,
            .pools = ipcs_ipcsinstance_1_cfg_buf_pools2,
            .rx_cb = &sysTestMngChanCb,
            .cb_arg = &sysTestMngChanArg,
        },
    },
},
};

struct IPCS_SHM_CFG_TYPE ipcs_cfg_instances[2] = {
{
    .local_shm_addr = 0x34fa1000,
    .remote_shm_addr = 0x34d81000,
    .shm_size = 0x9f000,
    .inter_core_tx_irq = 7,
    .inter_core_rx_irq = 6,
    .local_core = {
        .type = IPC_CORE_DEFAULT,
        .index = IPC_CORE_INDEX_0,
			.trusted = IPC_CORE_INDEX_0 | IPC_CORE_INDEX_1
				| IPC_CORE_INDEX_2 | IPC_CORE_INDEX_3
				| IPC_CORE_INDEX_4 | IPC_CORE_INDEX_5
				| IPC_CORE_INDEX_6 | IPC_CORE_INDEX_7
    },
    .remote_core = {
        .type = IPC_CORE_M7,
        .index = IPC_CORE_INDEX_0,
    },
    .num_channels = 5U,
    .channels = ipcs_cfg_channels0,
},
{
    .local_shm_addr = 0x350a1000,
    .remote_shm_addr = 0x35081000,
    .shm_size = 0x1f000,
    .inter_core_tx_irq = 11,
    .inter_core_rx_irq = 10,
    .local_core = {
        .type = IPC_CORE_DEFAULT,
        .index = IPC_CORE_INDEX_0,
			.trusted = IPC_CORE_INDEX_0 | IPC_CORE_INDEX_1
				| IPC_CORE_INDEX_2 | IPC_CORE_INDEX_3
				| IPC_CORE_INDEX_4 | IPC_CORE_INDEX_5
				| IPC_CORE_INDEX_6 | IPC_CORE_INDEX_7
    },
    .remote_core = {
        .type = IPC_CORE_M7,
        .index = IPC_CORE_INDEX_1,
    },
    .num_channels = 4U,
    .channels = ipcs_cfg_channels1,
},
};

struct IPCS_SHM_INSTANCES_CFG_TYPE ipcs_shm_instances_cfg = {
    .num_instances = 2U,
    .shm_cfg = ipcs_cfg_instances
};


#if defined(__cplusplus)
}
#endif

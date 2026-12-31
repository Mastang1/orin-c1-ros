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
#ifndef IPCS_IP_CFG_H
#define IPCS_IP_CFG_H

#if defined(__cplusplus)
extern "C"{
#endif

/**
 * SOURCE FILE VERSION INFORMATION
 */
#define IPCS_IP_CFG_VENDOR_ID                    206
#define IPCS_IP_CFG_MODULE_ID                    255
#define IPCS_IP_CFG_AR_RELEASE_MAJOR_VERSION     4
#define IPCS_IP_CFG_AR_RELEASE_MINOR_VERSION     4
#define IPCS_IP_CFG_AR_RELEASE_REVISION_VERSION  0
#define IPCS_IP_CFG_SW_MAJOR_VERSION             0
#define IPCS_IP_CFG_SW_MINOR_VERSION             9
#define IPCS_IP_CFG_SW_PATCH_VERSION             0

/*
* @brief            IPCS configuration for all instances
*
*/
extern struct IPCS_SHM_INSTANCES_CFG_TYPE ipcs_shm_instances_cfg;

/* Unmanaged channel callback functions */
void sysTestUnmChanCb(void *arg, const uint8 instance, int chan_id, void *mem);


/* Managed channel callback functions */
void demoIpcDataCb(void *arg, const uint8 instance, int chan_id, void *buf, size_t size);
void sysTestMngChanCb(void *arg, const uint8 instance, int chan_id, void *buf, size_t size);

#ifdef USING_OS_AUTOSAROS
#define IPCS_START_SEC_CONFIG_DATA_UNSPECIFIED
#include "Ipcs_MemMap.h"
#endif


/* Unmanaged channel callback function arguments */
extern const void* sysTestUnmChanArg;

/* Managed channel callback arguments */
extern const void* demoIpcCbArg;
extern const void* sysTestMngChanArg;

#ifdef USING_OS_AUTOSAROS
#define IPCS_STOP_SEC_CONFIG_DATA_UNSPECIFIED
#include "Ipcs_MemMap.h"
#endif

#if defined(__cplusplus)
}
#endif

#endif /* IPCS_IP_CFG_H */

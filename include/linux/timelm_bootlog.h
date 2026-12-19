/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _LINUX_TIMELM_BOOTLOG_H
#define _LINUX_TIMELM_BOOTLOG_H
#include <linux/init.h>
#include <linux/types.h>

#ifdef CONFIG_MACH_KONA_TIMELM_LAO_COM
void __init timelm_pmsg_start(void);
void timelm_pmsg_stop(void);
bool timelm_pmsg_active(void);
#else
static inline void timelm_pmsg_start(void) { }
static inline void timelm_pmsg_stop(void) { }
static inline bool timelm_pmsg_active(void) { return false; }
#endif
#endif

/******************************************************************************
 * isomount.h ---- "Check ISOs" on Linux: find or mount partition 1 first
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef __ISOMOUNT_H__
#define __ISOMOUNT_H__

#include "isocheck.h"

/*
 * Like isocheck(). part is "/dev/sdb1", which is mounted for the time of the
 * check if it is not mounted yet, or a folder.
 */
int isocheck_partition(const char *part, int full, stickcheck_print_pf print, isocheck_progress_pf progress, void *ctx);

#endif

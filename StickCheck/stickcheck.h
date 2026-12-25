/******************************************************************************
 * stickcheck.h ---- compare the boot files of a stick with the install package
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef __STICKCHECK_H__
#define __STICKCHECK_H__

#define STICKCHECK_OK         0   /* everything is the same as in the package */
#define STICKCHECK_DIFFERENT  1   /* something is changed, missing or added */
#define STICKCHECK_FAILED     2   /* could not check: no stick, other version, read error */

/* Read Length bytes at Offset of the whole disk. Both are multiples of 512. Returns 0 if OK. */
typedef int (*stickcheck_read_pf)(void *ctx, unsigned long long offset, void *buf, unsigned int length);

/* Gets one line of the report, in ASCII, without a line end. */
typedef void (*stickcheck_print_pf)(void *ctx, const char *line);

/*
 * boot: the 512 bytes of boot/boot.img
 * core: the unpacked boot/core.img.xz
 * part: the unpacked ventoy/ventoy.disk.img.xz (32 MB)
 */
int stickcheck
(
    stickcheck_read_pf read_disk,
    stickcheck_print_pf print,
    void *ctx,
    const unsigned char *boot,
    const unsigned char *core, unsigned int core_len,
    const unsigned char *part, unsigned int part_len
);

/* What the result means, for a window. The menu entry and the window have the title below. */
#define STICKCHECK_TITLE "Check Boot Files"
const char * stickcheck_verdict(int result);

#endif

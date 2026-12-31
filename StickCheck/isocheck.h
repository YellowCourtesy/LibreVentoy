/******************************************************************************
 * isocheck.h ---- look for damaged ISO files on a stick
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#ifndef __ISOCHECK_H__
#define __ISOCHECK_H__

#include "stickcheck.h"

/* Where the full check saves the checksums, in partition 1. "sha256sum -c" can read it from there. */
#define ISOCHECK_SUM_DIR   "ventoy"
#define ISOCHECK_SUM_NAME  "iso_checksums.sha256"

/*
 * The checksums that the distributions publish, made by build/iso-hashes.py. In
 * the folder of the package, where all installers start, and in partition 2.
 */
#define ISOCHECK_KNOWN     "ventoy/iso_known.txt"

/*
 * The keys with which distributions sign their checksum files, made by
 * build/iso-keys.py. Only in the folder of the package, for checksum files that
 * are next to an ISO.
 */
#define ISOCHECK_KEYS      "ventoy/iso_keys.txt"

/*
 * For the files in ISOCHECK_KNOWN: newer ones, and until when their version has
 * updates. Made by build/iso-newer.py. Only in the folder of the package.
 */
#define ISOCHECK_NEWER     "ventoy/iso_newer.txt"

/* When ISOCHECK_KNOWN was updated, as day/month/year. Needs 11 bytes. Empty if there is no list. */
void isocheck_list_date(char *date);

/*
 * Called often. percent goes from 0 to 100. Returns 1 to stop the check.
 */
typedef int (*isocheck_progress_pf)(void *ctx, int percent);

/*
 * Check all ISO files in root and its folders. root is where partition 1 is
 * mounted, in UTF-8 and without a slash at the end ("F:" on Windows).
 *
 * The quick check reads the parts of each ISO that say how long it is and
 * where things are. The full check also reads all of it, compares it with the
 * checksums that some ISO files contain, with the ones that the distributions
 * publish (ISOCHECK_KNOWN), with checksum files that are next to it, like
 * SHA256SUMS and SHA256SUMS.gpg, and with the ones that the last full check
 * saved. Only then it writes to the stick, and only that one file.
 *
 * Returns STICKCHECK_OK, STICKCHECK_DIFFERENT (something is damaged or
 * changed) or STICKCHECK_FAILED (nothing to check, or stopped).
 */
int isocheck(const char *root, int full, stickcheck_print_pf print, isocheck_progress_pf progress, void *ctx);

/* What the result means. Line 0 is always there, line 1 maybe. SC_MAX if not. */
stickcheck_text isocheck_verdict(int result, int line);

/*
 * How well a file was verified: 'g' green: signed by the distribution, 'y' yellow:
 * signed by a developer, 'o' orange: published, but not signed, 't' red-orange: only in a copy of a third party, 'n' grey: unknown,
 * 'r' red: damaged, changed or unreadable. 0 for a line without a color of its own.
 */
char isocheck_color(stickcheck_text id);

/* 1 if an empty line in front of this one makes the list easier to read */
int isocheck_new_part(stickcheck_text id);

#endif

/******************************************************************************
 * vtoyisocheck.c ---- "vtoycli isocheck": are the ISO files on the stick damaged?
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "isomount.h"
#include "vtoycli.h"

/* The percent goes to the screen only, so that it is not in a file with the result. */
static int g_percent = -1;

static void iso_print(void *ctx, stickcheck_text id, const char *arg)
{
    static int first = 1;
    char line[STICKCHECK_LINE_LEN];
    char color = isatty(STDOUT_FILENO) ? isocheck_color(id) : 0;

    (void)ctx;
    if (g_percent >= 0)
    {
        fprintf(stderr, "\r      \r");
        g_percent = -1;
    }
    stickcheck_english(line, id, arg);
    if (!first && isocheck_new_part(id))
    {
        printf("\n");
    }
    first = 0;
    if (color)
    {
        /* 38;5;208 is orange, 38;5;202 red-orange and 90 is grey. The basic colors have no orange. */
        printf("\033[1;%sm%s\033[0m\n", color == 'r' ? "31" : color == 'o' ? "38;5;208" : color == 't' ? "38;5;202" : color == 'y' ? "33" : color == 'g' ? "32" : "90", line);
    }
    else
    {
        printf("%s\n", line);
    }
    fflush(stdout);
}

static int iso_progress(void *ctx, int percent)
{
    if (*(int *)ctx && percent != g_percent)
    {
        g_percent = percent;
        fprintf(stderr, "\r%3d %%", percent);
        fflush(stderr);
    }
    return 0;
}

/* vtoycli isocheck quick|full /dev/sdb1|FOLDER */
int isocheck_main(int argc, char **argv)
{
    int i, rc;
    int screen = isatty(STDERR_FILENO);

    if (argc != 3 || (strcmp(argv[1], "quick") && strcmp(argv[1], "full")))
    {
        printf("Usage: vtoycli isocheck quick|full /dev/sdb1|FOLDER\n");
        return STICKCHECK_FAILED;
    }
    rc = isocheck_partition(argv[2], strcmp(argv[1], "full") == 0, iso_print, iso_progress, &screen);
    if (g_percent >= 0)
    {
        fprintf(stderr, "\r      \r");
        g_percent = -1;
    }
    for (i = 0; isocheck_verdict(rc, i) != SC_MAX; i++)
    {
        iso_print(NULL, isocheck_verdict(rc, i), "");
    }
    return rc;
}

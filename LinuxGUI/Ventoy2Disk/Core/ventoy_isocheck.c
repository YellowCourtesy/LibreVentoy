/******************************************************************************
 * ventoy_isocheck.c ---- "Check ISOs" of the installer windows
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The check runs in a thread, because it can take many minutes. The windows
 * start it, ask how far it is, and get the report at the end.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <pthread.h>
#include <ventoy_define.h>
#include <ventoy_disk.h>
#include <ventoy_util.h>
#include <isomount.h>

static pthread_mutex_t g_iso_mutex = PTHREAD_MUTEX_INITIALIZER;
static int g_iso_running = 0;
static int g_iso_stop = 0;
static int g_iso_percent = 0;
static int g_iso_full = 0;
static int g_iso_result = STICKCHECK_FAILED;
static char g_iso_part[128];
static char *g_iso_report = NULL;   /* the verdict comes before the details, but is known last */
static char *g_iso_details = NULL;
static int g_iso_pos = 0;

/* Like the lines of ventoy_stick_check, but with the letter of isocheck_color and ":" in front of the ones with a color. */
static void iso_add(char *report, int len, stickcheck_text id, const char *arg)
{
    char line[STICKCHECK_LINE_LEN];
    char mark[3] = { isocheck_color(id), ':', 0 };
    int n;

    stickcheck_english(line, id, arg);
    vlog("iso check: %s\n", line);

    n = snprintf(line, sizeof(line), "%s%s%s=%s\n", (g_iso_pos > 0 && isocheck_new_part(id)) ? "\n" : "",
        mark[0] ? mark : "", stickcheck_key(id), arg);
    if (n > 0 && n < (int)sizeof(line) && n < len - g_iso_pos)
    {
        memcpy(report + g_iso_pos, line, n + 1);
        g_iso_pos += n;
    }
}

static void iso_print(void *ctx, stickcheck_text id, const char *arg)
{
    (void)ctx;
    iso_add(g_iso_details, VTOY_ISO_REPORT_LEN - 1024, id, arg);
}

static int iso_progress(void *ctx, int percent)
{
    int stop;

    (void)ctx;
    pthread_mutex_lock(&g_iso_mutex);
    g_iso_percent = percent;
    stop = g_iso_stop;
    pthread_mutex_unlock(&g_iso_mutex);
    return stop;
}

static void * iso_thread(void *data)
{
    int i;
    int rc;
    size_t used;

    (void)data;
    vlog("===== check the ISO files of %s (%s) =====\n", g_iso_part, g_iso_full ? "full" : "quick");

    g_iso_pos = 0;
    g_iso_details[0] = 0;
    rc = isocheck_partition(g_iso_part, g_iso_full, iso_print, iso_progress, NULL);

    g_iso_pos = 0;
    g_iso_report[0] = 0;
    for (i = 0; isocheck_verdict(rc, i) != SC_MAX; i++)
    {
        iso_add(g_iso_report, VTOY_ISO_REPORT_LEN, isocheck_verdict(rc, i), "");
    }
    used = strlen(g_iso_report);
    snprintf(g_iso_report + used, VTOY_ISO_REPORT_LEN - used, "\n%s", g_iso_details);
    vlog("iso check result: %d\n", rc);

    pthread_mutex_lock(&g_iso_mutex);
    g_iso_result = rc;
    g_iso_percent = 100;
    g_iso_running = 0;
    pthread_mutex_unlock(&g_iso_mutex);
    return NULL;
}

/* Returns 0 if the check was started. */
int ventoy_iso_check_start(const char *partpath, int full)
{
    int rc = 1;
    pthread_t thread;
    pthread_attr_t attr;

    pthread_mutex_lock(&g_iso_mutex);
    if (!g_iso_running)
    {
        g_iso_report = g_iso_report ? g_iso_report : malloc(VTOY_ISO_REPORT_LEN);
        g_iso_details = g_iso_details ? g_iso_details : malloc(VTOY_ISO_REPORT_LEN);
        if (g_iso_report && g_iso_details)
        {
            snprintf(g_iso_part, sizeof(g_iso_part), "%s", partpath);
            g_iso_full = full;
            g_iso_stop = 0;
            g_iso_percent = 0;
            g_iso_running = 1;

            /* musl gives a thread only 128 KB, which is not enough for folders in folders. */
            pthread_attr_init(&attr);
            pthread_attr_setstacksize(&attr, SIZE_1MB);
            pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
            rc = pthread_create(&thread, &attr, iso_thread, NULL) ? 1 : 0;
            pthread_attr_destroy(&attr);
            g_iso_running = rc ? 0 : 1;
        }
    }
    pthread_mutex_unlock(&g_iso_mutex);
    return rc;
}

/* Returns 1 while the check runs. percent is from 0 to 100. */
int ventoy_iso_check_running(int *percent)
{
    int running;

    pthread_mutex_lock(&g_iso_mutex);
    running = g_iso_running;
    if (percent)
    {
        *percent = g_iso_percent;
    }
    pthread_mutex_unlock(&g_iso_mutex);
    return running;
}

/* Is or was the last check the full one? */
int ventoy_iso_check_is_full(void)
{
    int full;

    pthread_mutex_lock(&g_iso_mutex);
    full = g_iso_full;
    pthread_mutex_unlock(&g_iso_mutex);
    return full;
}

/* It ends soon after this, not at once. */
void ventoy_iso_check_stop(void)
{
    pthread_mutex_lock(&g_iso_mutex);
    g_iso_stop = 1;
    pthread_mutex_unlock(&g_iso_mutex);
}

/*
 * The result of the last check, a STICKCHECK_ value. The report is written
 * like that of ventoy_stick_check, with a color in front of some lines, see
 * iso_add. It has VTOY_ISO_REPORT_LEN bytes.
 */
int ventoy_iso_check_result(char *report)
{
    int rc = STICKCHECK_FAILED;

    pthread_mutex_lock(&g_iso_mutex);
    report[0] = 0;
    if (!g_iso_running && g_iso_report)
    {
        memcpy(report, g_iso_report, VTOY_ISO_REPORT_LEN);
        rc = g_iso_result;
    }
    pthread_mutex_unlock(&g_iso_mutex);
    return rc;
}

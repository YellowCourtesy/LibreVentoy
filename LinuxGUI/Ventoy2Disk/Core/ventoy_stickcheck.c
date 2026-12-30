/******************************************************************************
 * ventoy_stickcheck.c ---- "Check Boot Files" of the installer windows
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <linux/fs.h>
#include <ventoy_define.h>
#include <ventoy_disk.h>
#include <ventoy_util.h>
#include <stickcheck.h>

typedef struct check_ctx
{
    int fd;
    int pos;
    int len;
    char *report;
}check_ctx;

/* unxz has no argument for the caller, so where it writes has to be here. */
static pthread_mutex_t g_check_mutex = PTHREAD_MUTEX_INITIALIZER;
static uint8_t *g_check_buf = NULL;
static unsigned int g_check_len = 0;
static unsigned int g_check_max = 0;

static int check_xz_flush(void *src, unsigned int size)
{
    if (size > g_check_max - g_check_len)
    {
        return -1;
    }
    memcpy(g_check_buf + g_check_len, src, size);
    g_check_len += size;
    return (int)size;
}

static uint8_t * check_unxz(const char *file, unsigned int max, unsigned int *len)
{
    int rc;
    int inlen = 0;
    int xzlen = 0;
    void *xzbuf = NULL;

    *len = 0;
    if (ventoy_read_file_to_buf(file, 0, &xzbuf, &xzlen))
    {
        return NULL;
    }

    g_check_len = 0;
    g_check_max = max;
    g_check_buf = malloc(max);
    if (g_check_buf)
    {
        rc = unxz(xzbuf, xzlen, NULL, check_xz_flush, NULL, &inlen, NULL);
        vdebug("unxz %s rc:%d in:%d of %d out:%u\n", file, rc, inlen, xzlen, g_check_len);
        *len = rc ? 0 : g_check_len;
    }

    free(xzbuf);
    return g_check_buf;
}

static int check_read(void *ctx, unsigned long long offset, void *buf, unsigned int length)
{
    ssize_t n;
    int fd = ((check_ctx *)ctx)->fd;

    if (lseek(fd, (off_t)offset, SEEK_SET) < 0)
    {
        return 1;
    }
    while (length > 0)
    {
        n = read(fd, buf, length);
        if (n <= 0)
        {
            return 1;
        }
        buf = (char *)buf + n;
        length -= (unsigned int)n;
    }
    return 0;
}

static void check_add(check_ctx *check, const char *text)
{
    int n = (int)strlen(text);

    if (n < check->len - check->pos)
    {
        memcpy(check->report + check->pos, text, n + 1);
        check->pos += n;
    }
}

static void check_print(void *ctx, stickcheck_text id, const char *arg)
{
    char line[STICKCHECK_LINE_LEN];

    stickcheck_english(line, id, arg);
    vlog("check: %s\n", line);

    snprintf(line, sizeof(line), "%s=%s\n", stickcheck_key(id), arg);
    check_add((check_ctx *)ctx, line);
}

/*
 * Returns a STICKCHECK_ value and fills report, which has at least
 * VTOY_CHECK_REPORT_LEN bytes. Each line of it is the name of a text in
 * languages.json, a "=" and what to put in place of the %s in that text. An
 * empty line stays empty.
 */
int ventoy_stick_check(const char *devpath, char *report, int len)
{
    int i;
    int rc = STICKCHECK_FAILED;
    int bootlen = 0;
    unsigned int corelen = 0;
    unsigned int partlen = 0;
    void *boot = NULL;
    uint8_t *core = NULL;
    uint8_t *part = NULL;
    char *details = NULL;
    check_ctx ctx;

    pthread_mutex_lock(&g_check_mutex);
    vlog("===== check boot files of %s =====\n", devpath);

    memset(&ctx, 0, sizeof(ctx));
    report[0] = 0;
    ctx.fd = -1;
    ctx.len = len - 1024;   /* room for the result */
    ctx.report = details = calloc(1, len);
    if (!details)
    {
        goto end;
    }

    ventoy_read_file_to_buf("boot/boot.img", 0, &boot, &bootlen);
    core = check_unxz(VENTOY_FILE_STG1_IMG, SIZE_1MB, &corelen);
    part = check_unxz(VENTOY_FILE_DISK_IMG, VTOYEFI_PART_BYTES, &partlen);
    if (!boot || bootlen != 512 || !core || !part)
    {
        check_print(&ctx, SC_PACKAGE_DAMAGED, "");
        goto end;
    }

    ctx.fd = open(devpath, O_RDONLY | O_BINARY);
    if (ctx.fd < 0)
    {
        check_print(&ctx, SC_DISK_UNREADABLE, "");
        goto end;
    }
    rc = stickcheck(check_read, check_print, &ctx, boot, core, corelen, part, partlen);
    if (stickcheck_save_log(check_read, &ctx, STICKCHECK_LOG_NAME) == 0)
    {
        check_print(&ctx, SC_LOG_SAVED, STICKCHECK_LOG_NAME);
    }

end:
    ctx.pos = 0;
    ctx.len = len;
    ctx.report = report;
    for (i = 0; stickcheck_verdict(rc, i) != SC_MAX; i++)
    {
        check_print(&ctx, stickcheck_verdict(rc, i), "");
    }
    check_add(&ctx, "\n");
    if (details)
    {
        check_add(&ctx, details);
    }
    else
    {
        check_print(&ctx, SC_NO_MEMORY, "");
    }
    vlog("check result: %d\n", rc);
    if (ctx.fd >= 0)
    {
        close(ctx.fd);
    }
    free(details);
    free(boot);
    free(core);
    free(part);
    pthread_mutex_unlock(&g_check_mutex);
    return rc;
}

/* Before an update: put the checksums that the menu saved on the stick into the new partition 2. */
void ventoy_keep_sums(int fd, uint8_t *part)
{
    int rc = 1;
    uint8_t *sums;
    check_ctx ctx;

    memset(&ctx, 0, sizeof(ctx));
    ctx.fd = fd;
    sums = stickcheck_load_sums(check_read, &ctx);
    if (sums)
    {
        rc = stickcheck_put_sums(part, sums);
        free(sums);
    }
    vlog("saved checksums of ISO files: %s\n", rc ? "none" : "kept");
}

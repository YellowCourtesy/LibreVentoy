/******************************************************************************
 * vtoystickcheck.c ---- "vtoycli check": is the stick the same as the package?
 *
 * Part of LibreVentoy, not of Ventoy. Written by Claude.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

#include "stickcheck.h"
#include "vtoycli.h"

#define BOOT_LEN  512
#define PART_LEN  (32 * 1024 * 1024)
#define INPUT_MAX (BOOT_LEN + 2048 * 512 + PART_LEN)

static int check_read(void *ctx, unsigned long long offset, void *buf, unsigned int length)
{
    int fd = *(int *)ctx;
    ssize_t n;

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

static void check_print(void *ctx, stickcheck_text id, const char *arg)
{
    char line[STICKCHECK_LINE_LEN];

    (void)ctx;
    stickcheck_english(line, id, arg);
    printf("%s\n", line);
}

/*
 * vtoycli check /dev/sdb < FILES
 * FILES is boot.img, core.img and ventoy.disk.img one after the other. The
 * first and the last one always have the same size.
 */
int stickcheck_main(int argc, char **argv)
{
    int i;
    int fd;
    int rc;
    ssize_t n;
    size_t len = 0;
    unsigned char *in;

    if (argc != 2)
    {
        printf("Usage: vtoycli check /dev/sdb < FILES\n");
        return STICKCHECK_FAILED;
    }

    in = malloc(INPUT_MAX + 1);
    if (!in)
    {
        check_print(NULL, SC_NO_MEMORY, "");
        return STICKCHECK_FAILED;
    }
    while (len <= INPUT_MAX && (n = read(STDIN_FILENO, in + len, INPUT_MAX + 1 - len)) > 0)
    {
        len += (size_t)n;
    }
    if (len <= BOOT_LEN + PART_LEN || len > INPUT_MAX)
    {
        check_print(NULL, SC_PACKAGE_DAMAGED, "");
        free(in);
        return STICKCHECK_FAILED;
    }

    fd = open(argv[1], O_RDONLY);
    if (fd < 0)
    {
        printf("Failed to open %s\n", argv[1]);
        free(in);
        return STICKCHECK_FAILED;
    }

    rc = stickcheck(check_read, check_print, &fd, in, in + BOOT_LEN, (unsigned int)(len - BOOT_LEN - PART_LEN),
                    in + len - PART_LEN, PART_LEN);
    if (stickcheck_save_log(check_read, &fd, STICKCHECK_LOG_NAME) == 0)
    {
        check_print(NULL, SC_LOG_SAVED, STICKCHECK_LOG_NAME);
    }
    printf("\n");
    for (i = 0; stickcheck_verdict(rc, i) != SC_MAX; i++)
    {
        check_print(NULL, stickcheck_verdict(rc, i), "");
    }
    close(fd);
    free(in);
    return rc;
}

/*
 * vtoycli keepsums /dev/sdb < OLD_IMAGE > NEW_IMAGE
 * Both are ventoy.disk.img. The new one has the checksums and the boot log
 * of this stick. Returns 0 only if NEW_IMAGE is complete and has one of them.
 */
int keepsums_main(int argc, char **argv)
{
    int fd = -1;
    int rc = 1;
    ssize_t n;
    size_t len = 0;
    unsigned char *part = NULL;
    unsigned char *sums = NULL;

    if (argc != 2)
    {
        fprintf(stderr, "Usage: vtoycli keepsums /dev/sdb < OLD_IMAGE > NEW_IMAGE\n");
        return 1;
    }

    part = malloc(PART_LEN + 1);
    fd = open(argv[1], O_RDONLY);
    if (!part || fd < 0)
    {
        goto end;
    }
    while (len <= PART_LEN && (n = read(STDIN_FILENO, part + len, PART_LEN + 1 - len)) > 0)
    {
        len += (size_t)n;
    }
    if (len != PART_LEN)
    {
        goto end;
    }
    sums = stickcheck_load_kept(check_read, &fd);
    if (!sums || stickcheck_put_kept(part, sums))
    {
        goto end;
    }
    for (len = 0; len < PART_LEN; len += (size_t)n)
    {
        n = write(STDOUT_FILENO, part + len, PART_LEN - len);
        if (n <= 0)
        {
            goto end;
        }
    }
    rc = 0;

end:
    if (fd >= 0)
    {
        close(fd);
    }
    free(sums);
    free(part);
    return rc;
}

/*
 * Runs the check of the signed list of boot files on Linux. It is the code
 * that the Secure Boot loader uses. See test/bootlist.py.
 *
 * Usage: bootlist LIST...
 * Prints one number for each file: 0 if it is good, or which check failed.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "VtoyCert.h"

/* The size of VTOY_LIST in VtoyList.h */
#define LIST_SIZE 544

int main(int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++)
    {
        unsigned char data[8192], *exact;
        size_t len;
        FILE *f = fopen(argv[i], "rb");

        if (!f)
        {
            perror(argv[i]);
            return 1;
        }
        len = fread(data, 1, sizeof(data), f);
        fclose(f);
        if (len < LIST_SIZE)
        {
            fprintf(stderr, "%s is too short\n", argv[i]);
            return 1;
        }

        /* A buffer without room after it, so that AddressSanitizer sees every read past the end. */
        exact = malloc(len - LIST_SIZE + (len == LIST_SIZE));
        if (!exact)
        {
            return 1;
        }
        memcpy(exact, data + LIST_SIZE, len - LIST_SIZE);
        printf("%d\n", VtoyCertCheck(data, LIST_SIZE, exact, (unsigned int)(len - LIST_SIZE)));
        free(exact);
    }
    return 0;
}

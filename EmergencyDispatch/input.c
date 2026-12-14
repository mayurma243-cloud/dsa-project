/*
 * input.c - console input helpers built on fgets/strtol.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include "input.h"

void trim(char *s)
{
    char *start = s, *end;
    while (*start && isspace((unsigned char)*start)) start++;
    if (start != s) memmove(s, start, strlen(start) + 1);
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1])) end--;
    *end = '\0';
}

InputStatus read_line(const char *prompt, char *buf, size_t size)
{
    size_t len;
    int ch;

    if (prompt) { printf("%s", prompt); fflush(stdout); }
    if (fgets(buf, (int)size, stdin) == NULL) return INPUT_EOF;

    len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else if (!feof(stdin)) {
        /* line did not fit: discard the remainder so it is not read as the next answer */
        while ((ch = getchar()) != '\n' && ch != EOF)
            ;
        buf[0] = '\0';
        return INPUT_TOO_LONG;
    }
    trim(buf);
    return INPUT_OK;
}

InputStatus read_int(const char *prompt, int *out)
{
    char buf[64];
    char *end;
    long v;
    InputStatus st = read_line(prompt, buf, sizeof buf);

    if (st != INPUT_OK) return st == INPUT_TOO_LONG ? INPUT_INVALID : st;
    if (buf[0] == '\0') return INPUT_INVALID;
    errno = 0;
    v = strtol(buf, &end, 10);
    if (errno == ERANGE || *end != '\0' || v < INT_MIN || v > INT_MAX)
        return INPUT_INVALID;
    *out = (int)v;
    return INPUT_OK;
}

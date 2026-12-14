/*
 * input.h - safe line-based console input (no scanf pitfalls).
 */
#ifndef INPUT_H
#define INPUT_H

#include <stddef.h>

#define INPUT_BUF 256

typedef enum {
    INPUT_OK = 0,
    INPUT_EOF,        /* end of input stream                     */
    INPUT_TOO_LONG,   /* line longer than buffer; rest discarded */
    INPUT_INVALID     /* not a valid integer / out of range      */
} InputStatus;

void        trim(char *s);
InputStatus read_line(const char *prompt, char *buf, size_t size);
InputStatus read_int(const char *prompt, int *out);

#endif

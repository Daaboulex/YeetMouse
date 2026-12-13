#include "log.h"

#include <stdarg.h>
#include <stdio.h>

void yeetmouse_log(const char *format, ...) {
    va_list arguments;

    fputs("yeetmoused: ", stderr);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}
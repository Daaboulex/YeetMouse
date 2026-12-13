#ifndef YEETMOUSE_LOG_H
#define YEETMOUSE_LOG_H

/* The daemon logs to stderr, which systemd captures into the journal; manual
 * runs see it on the terminal. Nothing on the packet path logs at all. */

#ifdef __cplusplus
extern "C" {
#endif

void yeetmouse_log(const char *format, ...) __attribute__((format(printf, 1, 2)));

#ifdef __cplusplus
}
#endif

#endif /* YEETMOUSE_LOG_H */
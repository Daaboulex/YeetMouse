#ifndef YEETMOUSE_IPC_H
#define YEETMOUSE_IPC_H

/* The wire protocol between yeetmoused and its clients (yeetmousectl, the
 * GUI). Every message is a fixed 16-byte header followed by `length` payload
 * bytes. The payloads are the same structs the kernel ioctls carry, so the
 * configuration ABI lives in one place (shared_definitions.h) and the
 * daemon's commands mirror the kernel module's interface one for one:
 *
 *   YEETMOUSE_IOCTL_LOAD_PROFILE  -> YEETMOUSE_IPC_LOAD_PROFILE
 *   YEETMOUSE_IOCTL_DROP_PROFILE  -> YEETMOUSE_IPC_DROP_PROFILE
 *   YEETMOUSE_IOCTL_SET_DEVICES   -> YEETMOUSE_IPC_SET_DEVICES
 *   YEETMOUSE_IOCTL_CLAIM         -> YEETMOUSE_IPC_CLAIM (held until the
 *                                    connection closes, like the fd lifetime
 *                                    of the kernel claim)
 *   /sys/module/yeetmouse/parameters/ reads and writes
 *                                -> YEETMOUSE_IPC_GET_PARAM(ES) / SET_PARAM
 *   writing "1" to .../update    -> YEETMOUSE_IPC_APPLY
 *
 * All integers are little-endian; every platform YeetMouse runs on is.
 */

#ifdef __cplusplus
extern "C" {
#endif

#include "../shared_definitions.h"

#define YEETMOUSE_IPC_VERSION 1
#define YEETMOUSE_IPC_HEADER_SIZE 16
/* The largest payload a message carries: two LUT buffers plus their text. */
#define YEETMOUSE_IPC_MAX_PAYLOAD (2 * MAX_LUT_BUF_LEN + 4096)

enum yeetmouse_ipc_command {
    YEETMOUSE_IPC_PING = 1,     /* no payload; the reply names the daemon and its version */
    YEETMOUSE_IPC_STATUS,       /* no payload; the reply is the /dev/yeetmouse status text */
    YEETMOUSE_IPC_LOAD_PROFILE, /* struct yeetmouse_profile_args */
    YEETMOUSE_IPC_DROP_PROFILE, /* struct yeetmouse_name_args */
    YEETMOUSE_IPC_SET_DEVICES,  /* struct yeetmouse_devices_args */
    YEETMOUSE_IPC_CLAIM,        /* struct yeetmouse_name_args; released when the connection closes */
    YEETMOUSE_IPC_GET_PARAM,    /* NUL-terminated parameter name; the reply is the staged value */
    YEETMOUSE_IPC_SET_PARAM,    /* NUL-terminated name, NUL, then the value text */
    YEETMOUSE_IPC_GET_PARAMS,   /* no payload; the reply lists every staged parameter */
    YEETMOUSE_IPC_APPLY,        /* no payload; builds the default profile from the staged parameters */
    YEETMOUSE_IPC_COMMAND_COUNT
};

struct yeetmouse_ipc_header {
    __u32 version;
    __u32 command;
    __u32 length;
    __u32 reserved;
};

/* `status` is 0 on success or a negative errno; on a refusal the reply
 * payload carries the reason, the text the kernel logs and shows as the
 * "default refused reason=" status line. */
struct yeetmouse_ipc_reply {
    __u32 version;
    __s32 status;
    __u32 length;
    __u32 reserved;
};

/* The GET_PARAMS payload repeats this pair for every parameter, in the
 * order yeetcore_param_name() lists them. */
struct yeetmouse_ipc_param {
    __u32 name_length;
    __u32 value_length;
    /* followed by name_length bytes of name, a NUL, value_length bytes of
     * value and a NUL */
};

#ifdef __cplusplus
}
#endif

#endif /* YEETMOUSE_IPC_H */
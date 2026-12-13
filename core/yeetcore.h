#ifndef YEETCORE_H
#define YEETCORE_H

/* The userspace runtime of the YeetMouse engine.
 *
 * It owns the same profile table the kernel module publishes through
 * /dev/yeetmouse, behind an atomically swapped pointer, so the packet path
 * reads configuration without locks while updates publish a whole new
 * generation (the userspace counterpart of the kernel's RCU swap). Retired
 * generations are kept for a bounded number of updates before being freed.
 *
 * Every mutation mirrors one kernel ioctl and returns 0 or a negative errno.
 * When *problem is set to a non-NULL pointer before the call it receives the
 * refusal reason on failure, the same text the kernel logs and shows as the
 * "default refused reason=" status line. */

#ifdef __cplusplus
extern "C" {
#endif

#include <stddef.h>

#include "../shared_definitions.h"
#include "../driver/profile_table.h"

struct yeetcore;

/* One grabbed mouse as yeetmoused sees it, for the status text. */
struct yeetcore_mouse {
    __u16 vendor, product;
    bool through_receiver;
    __u16 receiver_vendor, receiver_product;
    const char *name;
};

struct yeetcore *yeetcore_new(void);

void yeetcore_free(struct yeetcore *core);

/* The live table: an atomic load, safe on the packet path. Its contents stay
 * valid until the next mutation plus the retained generations. */
const struct profile_table *yeetcore_table(struct yeetcore *core);

__u64 yeetcore_generation(struct yeetcore *core);

/* Mirrors YEETMOUSE_IOCTL_LOAD_PROFILE: install `args` as profile `args->name`,
 * replacing any profile of the same name. */
int yeetcore_load(struct yeetcore *core, const struct yeetmouse_profile_args *args, const char **problem);

/* Mirrors YEETMOUSE_IOCTL_DROP_PROFILE. */
int yeetcore_drop(struct yeetcore *core, const char *name);

/* Mirrors YEETMOUSE_IOCTL_SET_DEVICES. */
int yeetcore_set_devices(struct yeetcore *core, const struct yeetmouse_devices_args *args);

/* Mirrors YEETMOUSE_IOCTL_CLAIM: `id` names the client (yeetmoused uses one id
 * per socket connection) and holds profile `name` until yeetcore_release. */
int yeetcore_claim(struct yeetcore *core, __u64 id, const char *name);

void yeetcore_release(struct yeetcore *core, __u64 id);

/* The default profile and its device, replaced as one transaction the way the
 * kernel module's "update" parameter does it. */
int yeetcore_set_default(struct yeetcore *core, const struct yeetmouse_profile_args *args,
                         const struct accel_device *device, const char **problem);

/* The reason the last default set was refused, or NULL when the last one was
 * accepted. The string stays owned by the core. */
const char *yeetcore_default_problem(struct yeetcore *core);

/* Writes the /dev/yeetmouse status text (status version 1, the format
 * Profiles::ReadStatus parses) for the table plus `mice`. Returns the length
 * of the text excluding the NUL; when it does not fit in `size` the buffer
 * holds a prefix and the full length is still returned, so callers can grow
 * and retry instead of truncating silently. */
int yeetcore_status(struct yeetcore *core, const struct yeetcore_mouse *mice, int mouse_count, char *buffer,
                    size_t size);

#ifdef __cplusplus
}
#endif

#endif /* YEETCORE_H */
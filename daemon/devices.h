#ifndef YEETMOUSE_DEVICES_H
#define YEETMOUSE_DEVICES_H

/* Device discovery, grabbing and mirroring for yeetmoused: the userspace
 * counterpart of the kernel driver's input handler. Every mouse that passes
 * the same capability test as driver_match() is grabbed with EVIOCGRAB and
 * re-emitted through a uinput mirror, so the acceleration engine sits between
 * the physical device and libinput instead of inside the input core. */

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>

#include <libevdev/libevdev.h>
#include <linux/input.h>

#include "../core/yeetcore.h"
#include "packet.h"

/* The mirror preserves the physical device's vendor:product under BUS_VIRTUAL so
 * KWin and udev hwdb rules keep matching it, while marking phys so both the
 * kernel driver and a second daemon skip it. */
#define YEETMOUSE_VIRTUAL_VENDOR 0x0001
#define YEETMOUSE_VIRTUAL_PRODUCT 0x0001
#define YEETMOUSE_VIRTUAL_PHYS "yeetmouse-uinput"

/* One grabbed physical mouse and its virtual mirror. `next` links the list
 * owned by this module; the main loop walks it to build its poll set. */
struct yeetmouse_device {
    struct yeetmouse_device *next;
    int fd;                          /* the physical device, grabbed */
    struct libevdev *dev;            /* parsed capabilities of the physical device */
    int uinput_fd;                   /* the mirror; closing it destroys the mirror */
    char node[320];                  /* /dev/input/eventN of the physical device */
    char virtual_node[320];          /* /dev/input/eventM of the mirror, when known */
    struct input_id id;
    bool through_receiver;
    __u16 receiver_vendor, receiver_product;
    char uniq[YEETMOUSE_UNIQ_LEN];
    char phys[YEETMOUSE_PHYS_LEN];
    char name[128];
    struct yeetmouse_stream stream;
};

void yeetmouse_devices_init(void);

/* Releases every grab, destroys every mirror and forgets the list. */
void yeetmouse_devices_exit(void);

/* Adopts mice that appeared and drops mice that vanished. Safe to call on
 * every hotplug event; adopts nothing twice. */
void yeetmouse_devices_rescan(void);

struct yeetmouse_device *yeetmouse_devices_head(void);

/* Reads and processes everything pending on one device, writing the mirror
 * output as packets complete. Returns 0 while the device is alive, or -1 when
 * it vanished and was removed from the list (the pointer is then freed). */
int yeetmouse_devices_read(struct yeetmouse_device *device, const struct profile_table *table);

/* Fills at most `max` entries of `mice` with the owned mice, for the status
 * text; returns how many were filled. */
int yeetmouse_devices_mice(struct yeetcore_mouse *mice, int max);

/* Rewrites the libinput ignore rules for the owned mice so Plasma does not
 * act on the raw devices as well, and triggers udev for them. Best effort:
 * returns 0 when done or when nothing could be done (unprivileged), and logs
 * the reason once. Call after every rescan that changed the set. */
void yeetmouse_devices_udev_rules(void);

/* Removes the ignore rules again, so the mice return to libinput when the
 * daemon stops. */
void yeetmouse_devices_udev_clear(void);

#ifdef __cplusplus
}
#endif

#endif /* YEETMOUSE_DEVICES_H */
#ifndef YEETCORE_PARAMS_H
#define YEETCORE_PARAMS_H

/* The staged module-parameter set of the userspace engine: the text values a
 * client writes one by one (exactly like /sys/module/yeetmouse/parameters/)
 * and which YEETMOUSE_IPC_APPLY turns into a default profile and device in
 * one transaction, the way the kernel's "update" parameter does.
 *
 * Values are kept as text until apply, so a refused set leaves the previous
 * live profile untouched and the refusal readable, matching the module. */

#ifdef __cplusplus
extern "C" {
#endif

#include "../shared_definitions.h"
#include "yeetcore.h"

/* The largest value a parameter slot holds, matching the module's string
 * parameters; LUT buffers use the driver's MAX_LUT_BUF_LEN. */
#define YEETCORE_PARAM_MAX 4096

struct yeetcore_params;

struct yeetcore_params *yeetcore_params_new(void);

void yeetcore_params_free(struct yeetcore_params *params);

/* The name of parameter `index`, for listing and for validating a client's
 * request. Indexes run 0 to yeetcore_params_count() - 1. */
const char *yeetcore_param_name(const struct yeetcore_params *params, int index);

int yeetcore_params_count(const struct yeetcore_params *params);

/* Looks a parameter up by its module name; returns its index or -1. */
int yeetcore_params_find(const struct yeetcore_params *params, const char *name);

/* Reads the staged text of `index`; the pointer stays owned by the set. */
const char *yeetcore_param_get(const struct yeetcore_params *params, int index);

/* Stages `value` (NUL-terminated text) under `index`, replacing what was
 * there. Returns 0, or -EINVAL when the name is unknown or the value does
 * not fit the slot. */
int yeetcore_param_set(struct yeetcore_params *params, int index, const char *value);

/* Builds the default profile and device from the staged text, the way the
 * kernel module's default_args() does from its module parameters. Returns
 * NULL when the set is complete and valid, otherwise the refusal reason.
 * On success *args and *device hold the values to hand to
 * yeetcore_set_default(). The returned text is owned by this module and
 * stays valid until the next call. */
const char *yeetcore_params_apply(const struct yeetcore_params *params, struct yeetmouse_profile_args *args,
                                  struct accel_device *device);

#ifdef __cplusplus
}
#endif

#endif /* YEETCORE_PARAMS_H */
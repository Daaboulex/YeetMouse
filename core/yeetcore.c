#include "yeetcore.h"
#include "params.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define YEETCORE_STATUS_VERSION 1

/* Generations of retired tables and profiles kept before being freed. The
 * packet path holds a table pointer for the duration of one loop iteration,
 * so keeping the previous generation is already conservative; this mirrors
 * the kernel's synchronize_rcu() before kfree(). */
#define YEETCORE_RETAINED 2

#define YEETCORE_PROBLEM_LEN 256

/* One retired generation: the outgoing table struct and, when a profile left
 * the live chain with it (replaced, dropped or superseded as the default),
 * that profile. The profiles a retired table still shares with the live
 * table are owned by the live table and are not freed here. */
struct retired_entry {
    struct retired_entry *next;
    struct profile_table *table;
    struct accel_profile *profile;
};

struct yeetcore {
    _Atomic(struct profile_table *) table;
    pthread_mutex_t lock;
    struct retired_entry *retired;
    char default_problem[YEETCORE_PROBLEM_LEN];
};

struct yeetcore *yeetcore_new(void) {
    struct yeetcore *core = calloc(1, sizeof(*core));
    struct profile_table *table;
    struct accel_profile *profile;
    struct yeetmouse_profile_args args;
    struct accel_device device;
    struct yeetcore_params *params;
    const char *problem;

    if (!core)
        return NULL;
    pthread_mutex_init(&core->lock, NULL);
    table = calloc(1, sizeof(*table));
    if (!table) {
        free(core);
        return NULL;
    }
    /* Start with the same live default the kernel module starts with: the
     * defaults.h parameters applied once, so a client that reads status
     * before applying anything sees a usable profile. */
    params = yeetcore_params_new();
    if (!params) {
        free(table);
        free(core);
        return NULL;
    }
    problem = yeetcore_params_apply(params, &args, &device);
    profile = problem ? NULL : calloc(1, sizeof(*profile));
    if (!problem && !profile)
        problem = "the daemon ran out of memory";
    if (!problem)
        problem = profile_from_args(profile, &args);
    if (!problem) {
        table->default_profile = profile;
        table->default_device = device;
        table->generation = 1;
    } else {
        snprintf(core->default_problem, sizeof(core->default_problem), "%s", problem);
        free(profile);
    }
    atomic_store(&core->table, table);
    yeetcore_params_free(params);
    return core;
}

static void free_live_table(struct profile_table *table) {
    int i;

    for (i = 0; i < YEETMOUSE_MAX_PROFILES; i++)
        free(table->profiles[i].profile);
    free(table->default_profile);
    free(table);
}

void yeetcore_free(struct yeetcore *core) {
    struct retired_entry *entry;

    if (!core)
        return;
    pthread_mutex_lock(&core->lock);
    free_live_table(atomic_load(&core->table));
    entry = core->retired;
    while (entry) {
        struct retired_entry *next = entry->next;

        free(entry->table);
        free(entry->profile);
        free(entry);
        entry = next;
    }
    pthread_mutex_unlock(&core->lock);
    pthread_mutex_destroy(&core->lock);
    free(core);
}

const struct profile_table *yeetcore_table(struct yeetcore *core) {
    return atomic_load(&core->table);
}

const char *yeetcore_default_problem(struct yeetcore *core) {
    return core->default_problem[0] ? core->default_problem : NULL;
}

/* Moves the outgoing generation out of the way and frees everything beyond
 * the retained prefix. Callers hold the lock, and no reader is inside a
 * packet at the same time, so the trim is safe. */
static void retire(struct yeetcore *core, struct profile_table *old, struct accel_profile *unused) {
    struct retired_entry **link = &core->retired;
    struct retired_entry *entry = calloc(1, sizeof(*entry));
    int kept = 0;

    if (!entry) {
        free(old);
        free(unused);
        return;
    }
    entry->table = old;
    entry->profile = unused;
    entry->next = core->retired;
    core->retired = entry;
    while (*link) {
        kept++;
        if (kept > YEETCORE_RETAINED) {
            struct retired_entry *doomed = *link;

            *link = doomed->next;
            free(doomed->table);
            free(doomed->profile);
            free(doomed);
        } else {
            link = &(*link)->next;
        }
    }
}

static struct profile_table *table_copy(const struct profile_table *current) {
    struct profile_table *next = malloc(sizeof(*next));

    if (next)
        memcpy(next, current, sizeof(*next));
    return next;
}

/* Publishes `next` in place of the live table; `old_default` is the default
 * profile the previous generation referenced alone, if any. */
static void publish(struct yeetcore *core, struct profile_table *next, struct accel_profile *old_default) {
    struct profile_table *old = atomic_load(&core->table);

    next->generation = old->generation + 1;
    atomic_store(&core->table, next);
    retire(core, old, old_default);
}

int yeetcore_load(struct yeetcore *core, const struct yeetmouse_profile_args *args, const char **problem) {
    struct accel_profile *profile, *replaced = NULL;
    struct profile_table *next;
    const char *refusal;
    int error;

    pthread_mutex_lock(&core->lock);
    profile = calloc(1, sizeof(*profile));
    if (!profile) {
        pthread_mutex_unlock(&core->lock);
        if (problem)
            *problem = "the daemon ran out of memory";
        return -ENOMEM;
    }
    refusal = profile_from_args(profile, args);
    if (refusal) {
        free(profile);
        pthread_mutex_unlock(&core->lock);
        if (problem)
            *problem = refusal;
        return -EINVAL;
    }
    next = table_copy(atomic_load(&core->table));
    if (!next) {
        free(profile);
        pthread_mutex_unlock(&core->lock);
        if (problem)
            *problem = "the daemon ran out of memory";
        return -ENOMEM;
    }
    error = table_load(next, args->name, profile, &replaced);
    if (error) {
        free(profile);
        free(next);
        pthread_mutex_unlock(&core->lock);
        return error;
    }
    publish(core, next, replaced);
    pthread_mutex_unlock(&core->lock);
    return 0;
}

int yeetcore_drop(struct yeetcore *core, const char *name) {
    struct accel_profile *dropped = NULL;
    struct profile_table *next;
    int error;

    pthread_mutex_lock(&core->lock);
    next = table_copy(atomic_load(&core->table));
    if (!next) {
        pthread_mutex_unlock(&core->lock);
        return -ENOMEM;
    }
    error = table_drop(next, name, &dropped);
    if (error) {
        free(next);
        pthread_mutex_unlock(&core->lock);
        return error;
    }
    publish(core, next, dropped);
    pthread_mutex_unlock(&core->lock);
    return 0;
}

int yeetcore_set_devices(struct yeetcore *core, const struct yeetmouse_devices_args *args) {
    struct profile_table *next;
    int error;

    pthread_mutex_lock(&core->lock);
    next = table_copy(atomic_load(&core->table));
    if (!next) {
        pthread_mutex_unlock(&core->lock);
        return -ENOMEM;
    }
    error = table_set_devices(next, args);
    if (error) {
        free(next);
        pthread_mutex_unlock(&core->lock);
        return error;
    }
    publish(core, next, NULL);
    pthread_mutex_unlock(&core->lock);
    return 0;
}

int yeetcore_claim(struct yeetcore *core, __u64 id, const char *name) {
    struct profile_table *next;
    int error;

    pthread_mutex_lock(&core->lock);
    next = table_copy(atomic_load(&core->table));
    if (!next) {
        pthread_mutex_unlock(&core->lock);
        return -ENOMEM;
    }
    error = table_claim(next, id, name);
    if (error) {
        free(next);
        pthread_mutex_unlock(&core->lock);
        return error;
    }
    publish(core, next, NULL);
    pthread_mutex_unlock(&core->lock);
    return 0;
}

void yeetcore_release(struct yeetcore *core, __u64 id) {
    struct profile_table *next;
    const struct profile_table *table;
    int i;
    bool held = false;

    pthread_mutex_lock(&core->lock);
    table = atomic_load(&core->table);
    for (i = 0; i < table->claim_count; i++)
        held |= table->claims[i].id == id;
    if (held) {
        next = table_copy(table);
        if (next) {
            table_release(next, id);
            publish(core, next, NULL);
        }
    }
    pthread_mutex_unlock(&core->lock);
}

int yeetcore_set_default(struct yeetcore *core, const struct yeetmouse_profile_args *args,
                         const struct accel_device *device, const char **problem) {
    struct accel_profile *profile, *old_default;
    struct profile_table *next;
    const char *refusal;

    pthread_mutex_lock(&core->lock);
    profile = calloc(1, sizeof(*profile));
    if (!profile) {
        pthread_mutex_unlock(&core->lock);
        if (problem)
            *problem = "the daemon ran out of memory";
        return -ENOMEM;
    }
    refusal = yeetmouse_scaling_problem(device->pre_scale, device->min_time, device->max_time, device->fixed_time);
    if (!refusal)
        refusal = profile_from_args(profile, args);
    if (refusal) {
        /* Like the kernel module: the refused set is remembered and shown in
         * the status, while the profile before it stays live. */
        free(profile);
        snprintf(core->default_problem, sizeof(core->default_problem), "%s", refusal);
        pthread_mutex_unlock(&core->lock);
        if (problem)
            *problem = refusal;
        return -EINVAL;
    }
    next = table_copy(atomic_load(&core->table));
    if (!next) {
        free(profile);
        pthread_mutex_unlock(&core->lock);
        if (problem)
            *problem = "the daemon ran out of memory";
        return -ENOMEM;
    }
    old_default = next->default_profile;
    next->default_profile = profile;
    next->default_device = *device;
    core->default_problem[0] = '\0';
    publish(core, next, old_default);
    pthread_mutex_unlock(&core->lock);
    return 0;
}

/* Appends to the status buffer. Once the buffer is full the remaining
 * appends only count their length, so the return value is always the full
 * text length and the caller can retry with a larger buffer. */
struct status_buffer {
    char *buffer;
    size_t size, used;
};

static void status_printf(struct status_buffer *out, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void status_printf(struct status_buffer *out, const char *format, ...) {
    va_list arguments;
    size_t room;
    int written;

    va_start(arguments, format);
    room = out->size > out->used ? out->size - out->used : 0;
    written = vsnprintf(out->buffer + out->used, room, format, arguments);
    va_end(arguments);
    if (written > 0)
        out->used += (size_t) written;
}

/* Escapes like the kernel's seq_escape(): a backslash followed by the
 * character's three octal digits, for the characters in `escape`. */
static void status_escape(struct status_buffer *out, const char *text, const char *escape) {
    for (; *text; text++) {
        if (strchr(escape, *text))
            status_printf(out, "\\%03o", (unsigned char) *text);
        else
            status_printf(out, "%c", *text);
    }
}

static void mouse_status_line(struct status_buffer *out, const struct profile_table *table,
                              const struct yeetcore_mouse *mouse) {
    struct device_path path = {mouse->vendor, mouse->product, mouse->through_receiver, mouse->receiver_vendor,
                               mouse->receiver_product, ""};
    struct table_choice choice;

    yeetmouse_copy_uniq(path.uniq, mouse->uniq);
    choice = table_resolve(table, &path);

    status_printf(out, "mouse %04x:%04x", mouse->vendor, mouse->product);
    if (path.through_receiver)
        status_printf(out, " receiver=%04x:%04x", path.receiver_vendor, path.receiver_product);
    if (choice.line)
        status_printf(out, " line=%04x:%04x", choice.line->vendor, choice.line->product);
    if (path.uniq[0])
        status_printf(out, " uniq=%s", path.uniq);
    if (mouse->phys && mouse->phys[0])
        status_printf(out, " phys=%s", mouse->phys);
    if (choice.disabled)
        status_printf(out, " disabled");
    else if (choice.slot >= 0)
        status_printf(out, " profile=%s", table->profiles[choice.slot].name);
    else
        status_printf(out, " default");
    if (choice.claimed)
        status_printf(out, " claimed");
    status_printf(out, " name=");
    status_escape(out, mouse->name && mouse->name[0] ? mouse->name : "unknown", "\\\n");
    status_printf(out, "\n");
}

int yeetcore_status(struct yeetcore *core, const struct yeetcore_mouse *mice, int mouse_count, char *buffer,
                    size_t size) {
    const struct profile_table *table = atomic_load(&core->table);
    struct status_buffer out = {buffer, size, 0};
    int i;

    status_printf(&out, "version %d\ngeneration %llu\n", YEETCORE_STATUS_VERSION,
                  (unsigned long long) table->generation);
    status_printf(&out, "default digest=%016llx pre_scale=%lld min_time=%lld max_time=%lld fixed_time=%d\n",
                  table->default_profile ? (unsigned long long) table->default_profile->digest : 0ull,
                  (long long) table->default_device.pre_scale, (long long) table->default_device.min_time,
                  (long long) table->default_device.max_time, (int) table->default_device.fixed_time);
    if (core->default_problem[0])
        status_printf(&out, "default refused reason=%s\n", core->default_problem);
    for (i = 0; i < YEETMOUSE_MAX_PROFILES; i++)
        if (table->profiles[i].profile)
            status_printf(&out, "profile %s digest=%016llx\n", table->profiles[i].name,
                          (unsigned long long) table->profiles[i].profile->digest);
    for (i = 0; i < table->device_count; i++) {
        const struct device_line *line = &table->devices[i];

        if (line->disabled) {
            status_printf(&out, "device %04x:%04x disabled", line->vendor, line->product);
            if (line->uniq[0])
                status_printf(&out, " uniq=%s", line->uniq);
            status_printf(&out, "\n");
        } else {
            status_printf(&out, "device %04x:%04x profile=%s pre_scale=%lld min_time=%lld max_time=%lld fixed_time=%d",
                          line->vendor, line->product, table->profiles[line->profile].name,
                          (long long) line->device.pre_scale, (long long) line->device.min_time,
                          (long long) line->device.max_time, (int) line->device.fixed_time);
            if (line->uniq[0])
                status_printf(&out, " uniq=%s", line->uniq);
            status_printf(&out, "\n");
        }
    }
    for (i = 0; i < table->claim_count; i++)
        status_printf(&out, "claim profile=%s\n", table->profiles[table->claims[i].profile].name);
    for (i = 0; i < mouse_count; i++)
        mouse_status_line(&out, table, &mice[i]);
    if (out.used < out.size)
        out.buffer[out.used] = '\0';
    return (int) out.used;
}
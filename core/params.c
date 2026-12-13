#include "params.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../driver/defaults.h"

/* Converts a preprocessor define's value in defaults.h to a string, the same
 * way driver/accel.c does for the module parameters. */
#define _s(x) #x
#define s(x) _s(x)

/* One staged parameter: its module name, the largest text it holds and the
 * default the kernel module starts with. The order is the order a client
 * sees when listing parameters. */
struct param_slot {
    const char *name;
    unsigned short size;
    const char *deflt;
};

#define SMALL 64

static const struct param_slot slots[] = {
    {"AccelerationMode", SMALL, s(ACCELERATION_MODE)},
    {"InputCap", SMALL, s(INPUT_CAP)},
    {"Sensitivity", SMALL, s(SENSITIVITY)},
    {"RatioYX", SMALL, s(RATIO_YX)},
    {"OutputCap", SMALL, s(OUTPUT_CAP)},
    {"Offset", SMALL, s(OFFSET)},
    {"PreScale", SMALL, s(PRESCALE)},
    {"Acceleration", SMALL, s(ACCELERATION)},
    {"Exponent", SMALL, s(EXPONENT)},
    {"Midpoint", SMALL, s(MIDPOINT)},
    {"Motivity", SMALL, s(MOTIVITY)},
    {"UseSmoothing", SMALL, s(USE_SMOOTHING)},
    {"LutSize", SMALL, s(LUT_SIZE)},
    {"LutDataBuf", MAX_LUT_BUF_LEN, s(LUT_DATA)},
    {"LutDataBuf2", MAX_LUT_BUF_LEN, s(LUT_DATA_2)},
    {"InputSmoothHalfLife", SMALL, s(INPUT_SMOOTH_HALF_LIFE)},
    {"ScaleSmoothHalfLife", SMALL, s(SCALE_SMOOTH_HALF_LIFE)},
    {"OutputSmoothHalfLife", SMALL, s(OUTPUT_SMOOTH_HALF_LIFE)},
    {"AxisSnap", SMALL, s(AXIS_SNAP)},
    {"SpeedClamp", SMALL, s(SPEED_CLAMP)},
    {"RatioLR", SMALL, s(RATIO_LR)},
    {"RatioUD", SMALL, s(RATIO_UD)},
    {"ByComponent", SMALL, s(BY_COMPONENT)},
    {"AccelerationModeY", SMALL, s(ACCELERATION_MODE_Y)},
    {"AccelerationY", SMALL, s(ACCELERATION_Y)},
    {"ExponentY", SMALL, s(EXPONENT_Y)},
    {"MidpointY", SMALL, s(MIDPOINT_Y)},
    {"MotivityY", SMALL, s(MOTIVITY_Y)},
    {"UseSmoothingY", SMALL, s(USE_SMOOTHING_Y)},
    {"InputOffsetY", SMALL, s(INPUT_OFFSET_Y)},
    {"LegacyCapY", SMALL, s(LEGACY_CAP_Y)},
    {"LutVelocityY", SMALL, s(LUT_VELOCITY_Y)},
    {"LutSizeY", SMALL, s(LUT_SIZE_Y)},
    {"LutDataBufY", MAX_LUT_BUF_LEN, s(LUT_DATA_Y)},
    {"LutDataBufY2", MAX_LUT_BUF_LEN, s(LUT_DATA_Y_2)},
    {"_CustomCurveDataAggregate", MAX_LUT_BUF_LEN, s(CC_DATA_AGGREGATE)},
    {"RotationAngle", SMALL, s(ROTATION_ANGLE)},
    {"AngleSnap_Threshold", SMALL, s(ANGLE_SNAPPING_THRESHOLD)},
    {"AngleSnap_Angle", SMALL, s(ANGLE_SNAPPING_ANGLE)},
    {"MinTime", SMALL, s(MIN_TIME)},
    {"MaxTime", SMALL, s(MAX_TIME)},
    {"FixedTime", SMALL, s(FIXED_TIME)},
    {"TruncateCarry", SMALL, s(TRUNCATE_CARRY)},
    {"ClockOnAnyReport", SMALL, s(CLOCK_ON_ANY_REPORT)},
    {"LpNorm", SMALL, s(LP_NORM)},
    {"DomainX", SMALL, s(DOMAIN_X)},
    {"DomainY", SMALL, s(DOMAIN_Y)},
    {"RangeX", SMALL, s(RANGE_X)},
    {"RangeY", SMALL, s(RANGE_Y)},
    {"InputOffset", SMALL, s(INPUT_OFFSET)},
    {"LegacyCap", SMALL, s(LEGACY_CAP)},
    {"LutVelocity", SMALL, s(LUT_VELOCITY)},
    {"ExactMath", SMALL, s(EXACT_MATH)},
};

#define PARAM_COUNT ((int)(sizeof(slots) / sizeof(slots[0])))

struct yeetcore_params {
    unsigned short offset[PARAM_COUNT];
    char *values;
};

struct yeetcore_params *yeetcore_params_new(void) {
    struct yeetcore_params *params = calloc(1, sizeof(*params));
    unsigned total = 0;
    int i;

    if (!params)
        return NULL;
    for (i = 0; i < PARAM_COUNT; i++) {
        params->offset[i] = (unsigned short) total;
        total += slots[i].size;
    }
    params->values = calloc(1, total);
    if (!params->values) {
        free(params);
        return NULL;
    }
    for (i = 0; i < PARAM_COUNT; i++)
        memcpy(params->values + params->offset[i], slots[i].deflt, strlen(slots[i].deflt) + 1);
    return params;
}

void yeetcore_params_free(struct yeetcore_params *params) {
    if (!params)
        return;
    free(params->values);
    free(params);
}

const char *yeetcore_param_name(const struct yeetcore_params *params, int index) {
    (void) params;
    if (index < 0 || index >= PARAM_COUNT)
        return NULL;
    return slots[index].name;
}

int yeetcore_params_count(const struct yeetcore_params *params) {
    (void) params;
    return PARAM_COUNT;
}

int yeetcore_params_find(const struct yeetcore_params *params, const char *name) {
    (void) params;
    for (int i = 0; i < PARAM_COUNT; i++)
        if (strcmp(slots[i].name, name) == 0)
            return i;
    return -1;
}

static const char *slot_text(const struct yeetcore_params *params, int index) {
    return params->values + params->offset[index];
}

const char *yeetcore_param_get(const struct yeetcore_params *params, int index) {
    if (index < 0 || index >= PARAM_COUNT)
        return NULL;
    return slot_text(params, index);
}

int yeetcore_param_set(struct yeetcore_params *params, int index, const char *value) {
    size_t length;

    if (index < 0 || index >= PARAM_COUNT)
        return -EINVAL;
    length = strlen(value);
    if (length >= slots[index].size)
        return -EINVAL;
    memcpy(params->values + params->offset[index], value, length + 1);
    return 0;
}

/* The parsers below mirror driver/accel.c's READ_FLAG, READ_FIXED and
 * READ_COUNT macros over the module parameters: kstrtou8/kstrtou32 for whole
 * numbers and FP64_FromString for floats, each refusing anything that is not
 * exactly one value. Failures are reported as "<name> <reason>" in the
 * apply state's message buffer. */

#define FLAG_FAIL "is not a whole number up to 255"
#define COUNT_FAIL "is not a whole number"
#define FIXED_FAIL "is not a number"

struct apply_state {
    const struct yeetcore_params *params;
    char message[128];
};

/* The refusal text outlives the apply call: callers keep the pointer, so it
 * lives in a module-owned buffer, valid until the next apply. */
static char published_message[128];

static const char *publish_message(struct apply_state *state) {
    snprintf(published_message, sizeof(published_message), "%s", state->message);
    return published_message;
}

static void fail(struct apply_state *state, const char *name, const char *reason) {
    snprintf(state->message, sizeof(state->message), "%s %s", name, reason);
}

static const char *apply_text(struct apply_state *state, const char *name, const char **text) {
    int index = yeetcore_params_find(state->params, name);

    if (index < 0) {
        fail(state, name, "is not a known parameter");
        return state->message;
    }
    *text = slot_text(state->params, index);
    return NULL;
}

static const char *parse_whole(const char *text, unsigned long limit, unsigned long *out) {
    char *end;
    unsigned long value;

    while (*text == ' ' || *text == '\t' || *text == '\n' || *text == '\r')
        text++;
    if (*text == '\0')
        return COUNT_FAIL;
    value = strtoul(text, &end, 10);
    if (end == text)
        return COUNT_FAIL;
    while (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')
        end++;
    if (*end != '\0' || value > limit)
        return COUNT_FAIL;
    *out = value;
    return NULL;
}

static int apply_flag(struct apply_state *state, const char *name, __u8 *out) {
    const char *text, *problem = apply_text(state, name, &text);
    unsigned long value;

    if (problem)
        return 1;
    problem = parse_whole(text, 255, &value);
    if (problem) {
        fail(state, name, FLAG_FAIL);
        return 1;
    }
    *out = (__u8) value;
    return 0;
}

static int apply_fixed(struct apply_state *state, const char *name, __s64 *out) {
    const char *text, *problem = apply_text(state, name, &text);
    FP_LONG value = 0;
    int used;

    if (problem)
        return 1;
    used = FP64_FromString(text, &value);
    if (used <= 0 || text[used] != '\0') {
        fail(state, name, FIXED_FAIL);
        return 1;
    }
    *out = value;
    return 0;
}

#define FLAG(name, field)                            \
    do {                                             \
        if (apply_flag(&state, name, &tmp))          \
            return publish_message(&state);          \
        args->field = tmp;                           \
    } while (0)

#define FIXED(name, field)                               \
    do {                                                 \
        __s64 value;                                     \
        if (apply_fixed(&state, name, &value))           \
            return publish_message(&state);              \
        args->field = value;                             \
    } while (0)

/* The device's four values live outside the profile arguments. */
#define DEVICE_FIXED(name, field)                        \
    do {                                                 \
        __s64 value;                                     \
        if (apply_fixed(&state, name, &value))           \
            return publish_message(&state);              \
        device->field = value;                           \
    } while (0)

/* Builds the LUT arguments of one curve from the staged text, the way
 * driver/accel.c's lut_complete() does. The mismatch message names the X
 * buffers for both curves, exactly like the kernel module does. */
static const char *apply_lut(struct apply_state *state, struct yeetmouse_curve_args *curve, const char *size_name,
                             const char *first_name, const char *second_name) {
    const char *first, *second, *problem;
    unsigned long points = 0;

    problem = apply_text(state, size_name, &first);
    if (problem)
        return problem;
    problem = parse_whole(first, 0xfffffffful, &points);
    if (problem) {
        fail(state, size_name, COUNT_FAIL);
        return publish_message(state);
    }
    if ((problem = apply_text(state, first_name, &first)))
        return problem;
    if ((problem = apply_text(state, second_name, &second)))
        return problem;
    curve->lut_size = (__u32) points;
    /* __s64 and FP_LONG are the same 64 bits but can be distinct types on
     * some architectures (long long vs long); the cast keeps the ABI. */
    if (curve->lut_size !=
        accel_lut_parse(first, second, points, (FP_LONG *) curve->lut_x, (FP_LONG *) curve->lut_y))
        return "LutDataBuf and LutDataBuf2 do not hold LutSize points";
    return NULL;
}

const char *yeetcore_params_apply(const struct yeetcore_params *params, struct yeetmouse_profile_args *args,
                                  struct accel_device *device) {
    struct apply_state state = {params, {0}};
    __u8 tmp = 0;

    memset(args, 0, sizeof(*args));
    memset(device, 0, sizeof(*device));
    /* The default profile the module parameters build, named as the kernel
     * module's default_args() names it. */
    strcpy(args->name, "default");

    FLAG("AccelerationMode", x.mode);
    FLAG("UseSmoothing", x.use_smoothing);
    FIXED("Acceleration", x.acceleration);
    FIXED("Exponent", x.exponent);
    FIXED("Midpoint", x.midpoint);
    FIXED("Motivity", x.motivity);
    FIXED("InputOffset", x.input_offset);
    FIXED("LegacyCap", x.legacy_cap);
    FLAG("LutVelocity", x.lut_velocity);

    FLAG("ByComponent", by_component);
    FLAG("AccelerationModeY", y.mode);
    FLAG("UseSmoothingY", y.use_smoothing);
    FIXED("AccelerationY", y.acceleration);
    FIXED("ExponentY", y.exponent);
    FIXED("MidpointY", y.midpoint);
    FIXED("MotivityY", y.motivity);
    FIXED("InputOffsetY", y.input_offset);
    FIXED("LegacyCapY", y.legacy_cap);
    FLAG("LutVelocityY", y.lut_velocity);

    FIXED("Sensitivity", sensitivity);
    FIXED("RatioYX", ratio_yx);
    FIXED("OutputCap", output_cap);
    FIXED("InputCap", input_cap);
    FIXED("Offset", offset);
    FIXED("RotationAngle", rotation_angle);
    FIXED("AngleSnap_Angle", angle_snap_angle);
    FIXED("AngleSnap_Threshold", angle_snap_threshold);
    FIXED("LpNorm", lp_norm);
    FIXED("DomainX", domain_x);
    FIXED("DomainY", domain_y);
    FIXED("RangeX", range_x);
    FIXED("RangeY", range_y);
    FIXED("InputSmoothHalfLife", input_half_life);
    FIXED("ScaleSmoothHalfLife", scale_half_life);
    FIXED("OutputSmoothHalfLife", output_half_life);
    FIXED("AxisSnap", axis_snap);
    FIXED("SpeedClamp", speed_clamp);
    FIXED("RatioLR", ratio_lr);
    FIXED("RatioUD", ratio_ud);
    FLAG("TruncateCarry", truncate_carry);
    FLAG("ClockOnAnyReport", clock_on_any_report);
    FLAG("ExactMath", exact_math);

    DEVICE_FIXED("PreScale", pre_scale);
    DEVICE_FIXED("MinTime", min_time);
    DEVICE_FIXED("MaxTime", max_time);
    if (apply_flag(&state, "FixedTime", &tmp))
        return publish_message(&state);
    if (tmp > 1)
        return "FixedTime is not 0 or 1";
    device->fixed_time = (char) tmp;

    if (yeetmouse_mode_uses_lut(args->x.mode)) {
        const char *problem = apply_lut(&state, &args->x, "LutSize", "LutDataBuf", "LutDataBuf2");

        if (problem)
            return problem;
    }
    if (args->by_component && yeetmouse_mode_uses_lut(args->y.mode)) {
        const char *problem = apply_lut(&state, &args->y, "LutSizeY", "LutDataBufY", "LutDataBufY2");

        if (problem)
            return problem;
    }
    return NULL;
}
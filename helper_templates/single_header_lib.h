#ifndef MYLIB_H
#define MYLIB_H

/* ==================== CONFIGURATION ==================== */

#ifndef MYLIB_API
#define MYLIB_API extern
#endif

/* ==================== PUBLIC TYPES ===================== */

typedef struct {
    float x;
    float y;
} mylib_vec2;

typedef enum {
    MYLIB_AXIS_X,
    MYLIB_AXIS_Y,
} mylib_axis;

/* ==================== PUBLIC API ======================= */

MYLIB_API float mylib_add(float a, float b);
MYLIB_API float mylib_length(mylib_vec2 v);
MYLIB_API float mylib_component(mylib_vec2 v, mylib_axis axis);

#endif /* MYLIB_H */

/* ==================== IMPLEMENTATION =================== */

#ifdef MYLIB_IMPLEMENTATION
#ifndef MYLIB_IMPLEMENTED
#define MYLIB_IMPLEMENTED

#include <math.h>

/* Private functions */

static float mylib_square(float x) { return x * x; }

/* Public functions */

MYLIB_API float mylib_add(float a, float b) { return a + b; }

MYLIB_API float mylib_length(mylib_vec2 v) { return sqrtf(mylib_square(v.x) + mylib_square(v.y)); }

MYLIB_API float mylib_component(mylib_vec2 v, mylib_axis axis) {
    switch (axis) {
    case MYLIB_AXIS_X: return v.x;
    case MYLIB_AXIS_Y: return v.y;
    }
    return 0.0f;
}

#endif /* MYLIB_IMPLEMENTED */
#endif /* MYLIB_IMPLEMENTATION */

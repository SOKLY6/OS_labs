#include "functions.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>

int main(void) {
    const float invalid[][3] = {
        {0, 1, 2}, {0, 1, nextafterf(1.0f, INFINITY)},
        {-2, -1, 2}, {-1, 1, 3},
        {0, 0, 0.1f}, {1, 1, 1}, {2, 1, 2},
        {0, 1, 0}, {0, 1, -0.1f},
        {NAN, 1, 0.1f}, {0, NAN, 0.1f}, {0, 1, NAN},
        {-INFINITY, 1, 0.1f}, {0, INFINITY, 0.1f},
        {0, 1, INFINITY}, {0, 1, -INFINITY},
        {1, 2, FLT_TRUE_MIN}
    };
    for (size_t i = 0; i < sizeof(invalid) / sizeof(invalid[0]); ++i)
        assert(isnan(SinIntegral(invalid[i][0], invalid[i][1], invalid[i][2])));

    /* One interval, including the equality e == B-A. */
#ifdef MIDPOINT
    const double expected = sin(0.5);
#else
    const double expected = sin(1.0) / 2;
#endif
    assert(fabs(SinIntegral(0, 1, 1) - expected) < 1e-6);
    assert(isfinite(SinIntegral(0, 1, nextafterf(1.0f, 0.0f))));
    assert(fabs(SinIntegral(0, 1, 0.001f) - (1 - cos(1.0))) < 1e-5);
    assert(fabs(SinIntegral(-1, 0, 0.001f) - (cos(1.0) - 1)) < 1e-5);
    assert(fabs(SinIntegral(-1, 1, 0.001f)) < 1e-5);
    /* A final partial interval remains supported. */
    assert(fabs(SinIntegral(0, 1, 0.3f) - (1 - cos(1.0))) < 0.004);
    /* B-A exceeds FLT_MAX, but is representable in double. */
    assert(isfinite(SinIntegral(-FLT_MAX, FLT_MAX, FLT_MAX)));
    const float reversed[][3] = {
        {1, 0, 1}, {1, 0, 0.001f}, {1, 0, 0.3f},
        {0, -1, 0.001f}, {1, -1, 0.3f},
        {FLT_MAX, -FLT_MAX, FLT_MAX}
    };
    for (size_t i = 0; i < sizeof(reversed) / sizeof(reversed[0]); ++i) {
        float a = reversed[i][0], b = reversed[i][1], step = reversed[i][2];
        float value = SinIntegral(a, b, step);
        assert(isfinite(value));
        assert(value == -SinIntegral(b, a, step));
    }
    assert(fabs(SinIntegral(1, 0, 0.001f) - (cos(1.0) - 1)) < 1e-5);
    puts("PASS: invalid arguments, numerical boundaries and reversed intervals");
    return 0;
}

#ifndef JOINT_OUTPUT_COMMAND_H
#define JOINT_OUTPUT_COMMAND_H
#include <stdint.h>
#include "joint_bringup_config.h"
/* Strict JP1=<output deg> / JV2=<output rpm>, no exponent or junk suffix.
 * Success returns motor-shaft target. Rejection leaves all outputs untouched. */
static __inline int joint_output_decode(const uint8_t *s, uint32_t n,
                                        uint8_t *axis, uint8_t *mode, float *target)
{
    uint32_t i = 4u;
    uint8_t dot = 0u, digits = 0u;
    float sign = 1.0f, value = 0.0f, fraction = 0.1f, limit;
    if (n < 5u || s[0] != 'J' || (s[1] != 'P' && s[1] != 'V') ||
        (s[2] != '1' && s[2] != '2') || s[3] != '=') return 0;
    limit = s[1] == 'P' ? JOINT_OUTPUT_POSITION_LIMIT_DEG : JOINT_OUTPUT_SPEED_LIMIT_RPM;
    if (s[i] == '-' || s[i] == '+')
    {
        if (s[i] == '-') sign = -1.0f;
        ++i;
    }
    for (; i < n; ++i)
    {
        if (s[i] == '.')
        {
            if (dot) return 0;
            dot = 1u;
        }
        else
        {
            if (s[i] < '0' || s[i] > '9') return 0;
            digits = 1u;
            if (dot) { value += (float)(s[i] - '0') * fraction; fraction *= 0.1f; }
            else value = value * 10.0f + (float)(s[i] - '0');
            if (value > limit) return 0;
        }
    }
    if (!digits || JOINT_GEAR_RATIO <= 0.0f) return 0;
    *axis = (uint8_t)(s[2] - '1');
    *mode = (uint8_t)(s[1] == 'P' ? 1u : 2u);
    *target = sign * value * JOINT_GEAR_RATIO;
    return 1;
}
/* Error and result are motor RPM; bound is specified in output RPM/s. */
static __inline float joint_output_ramp_delta(float error, float dt_s)
{
    float limit;
    if (dt_s <= 0.0f || dt_s > 0.05f) return 0.0f;
    limit = JOINT_OUTPUT_ACCEL_RPM_PER_S * JOINT_GEAR_RATIO * dt_s;
    if (error > limit) return limit;
    if (error < -limit) return -limit;
    return error;
}
#endif

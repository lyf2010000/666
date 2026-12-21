#include "joint_safety.h"

static void fault(volatile joint_safety_t *s, joint_fault_t reason)
{
    if (s->state != JOINT_SAFE_FAULT)
    {
        s->fault = reason;
        s->state = JOINT_SAFE_FAULT;
    }
}

void joint_safety_init(volatile joint_safety_t *s)
{
    s->state = JOINT_SAFE_DISABLED;
    s->fault = JOINT_FAULT_NONE;
    s->offset_a = s->offset_b = s->max_delta_counts = 0;
    s->last_sample_ms = s->sample_timeout_ms = 0;
    s->encoder_age_cycles = 0;
}

int joint_safety_arm(volatile joint_safety_t *s, uint16_t a, uint16_t b, uint16_t limit, uint32_t timeout,
                     uint32_t now)
{
    if (s->state != JOINT_SAFE_DISABLED || s->fault != JOINT_FAULT_NONE)
        return 0;
    if (a == 0 || a >= 4095 || b == 0 || b >= 4095 || limit == 0 || limit >= a ||
        limit >= (4095u - a) || limit >= b || limit >= (4095u - b) || timeout == 0 ||
        timeout > 1000u)
    {
        fault(s, JOINT_FAULT_CONFIG);
        return 0;
    }
    s->offset_a = a;
    s->offset_b = b;
    s->max_delta_counts = limit;
    s->sample_timeout_ms = timeout;
    s->last_sample_ms = now;
    s->state = JOINT_SAFE_READY;
    return 1;
}

void joint_safety_sample(volatile joint_safety_t *s, uint16_t a, uint16_t b, uint32_t now)
{
    int32_t da, db, dc;
    if (s->state != JOINT_SAFE_READY)
        return;
    if ((int32_t)(now - s->last_sample_ms) > (int32_t)s->sample_timeout_ms)
    {
        fault(s, JOINT_FAULT_TIMEOUT);
        return;
    }
    if (a == 0 || a >= 4095 || b == 0 || b >= 4095)
    {
        fault(s, JOINT_FAULT_ADC);
        return;
    }
    da = (int32_t)a - s->offset_a;
    db = (int32_t)b - s->offset_b;
    dc = -da - db;
    if (da > s->max_delta_counts || da < -(int32_t)s->max_delta_counts ||
        db > s->max_delta_counts || db < -(int32_t)s->max_delta_counts ||
        dc > s->max_delta_counts || dc < -(int32_t)s->max_delta_counts)
    {
        fault(s, JOINT_FAULT_CURRENT);
        return;
    }
    s->last_sample_ms = now;
}

void joint_safety_check_timeout(volatile joint_safety_t *s, uint32_t now)
{
    if (s->state == JOINT_SAFE_READY &&
        (int32_t)(now - s->last_sample_ms) > (int32_t)s->sample_timeout_ms)
        fault(s, JOINT_FAULT_TIMEOUT);
}

void joint_safety_driver_fault(volatile joint_safety_t *s)
{
    fault(s, JOINT_FAULT_DRIVER);
}
void joint_safety_disarm(volatile joint_safety_t *s)
{
    if (s->state == JOINT_SAFE_READY)
        s->state = JOINT_SAFE_DISABLED;
}

void joint_safety_adc_fault(volatile joint_safety_t *s)
{
    fault(s, JOINT_FAULT_ADC);
}

void joint_safety_encoder_refresh(volatile joint_safety_t *s)
{
    if (s->state == JOINT_SAFE_READY)
        s->encoder_age_cycles = 0;
}
void joint_safety_encoder_tick(volatile joint_safety_t *s, uint32_t limit_cycles)
{
    if (s->state != JOINT_SAFE_READY)
        return;
    if (limit_cycles == 0u)
    {
        fault(s, JOINT_FAULT_CONFIG);
        return;
    }
    /* Saturate: prolonged outage must never wrap to healthy. */
    if (s->encoder_age_cycles < limit_cycles)
        ++s->encoder_age_cycles;
    if (s->encoder_age_cycles >= limit_cycles)
        fault(s, JOINT_FAULT_ENCODER);
}

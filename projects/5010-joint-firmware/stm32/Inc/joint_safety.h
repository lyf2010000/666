#ifndef JOINT_SAFETY_H
#define JOINT_SAFETY_H
#include <stdint.h>

/* Pure software protection logic. Both channels must have matched current
 * polarity and gain; phase C is reconstructed as -(A+B). The caller must
 * disable PWM/ENABLE whenever state is not READY. This module alone does not
 * switch hardware off. */
typedef enum
{
    JOINT_SAFE_DISABLED,
    JOINT_SAFE_READY,
    JOINT_SAFE_FAULT
} joint_safe_state_t;
typedef enum
{
    JOINT_FAULT_NONE,
    JOINT_FAULT_CONFIG,
    JOINT_FAULT_CURRENT,
    JOINT_FAULT_ADC,
    JOINT_FAULT_TIMEOUT,
    JOINT_FAULT_DRIVER,
    JOINT_FAULT_ENCODER
} joint_fault_t;
typedef struct
{
    joint_safe_state_t state;
    joint_fault_t fault;
    uint16_t offset_a, offset_b, max_delta_counts;
    uint32_t last_sample_ms, sample_timeout_ms;
    uint32_t encoder_age_cycles;
} joint_safety_t;

void joint_safety_init(volatile joint_safety_t *s);
int joint_safety_arm(volatile joint_safety_t *s, uint16_t offset_a, uint16_t offset_b,
                     uint16_t max_delta_counts, uint32_t sample_timeout_ms, uint32_t now_ms);
void joint_safety_sample(volatile joint_safety_t *s, uint16_t a, uint16_t b, uint32_t now_ms);
void joint_safety_check_timeout(volatile joint_safety_t *s, uint32_t now_ms);
void joint_safety_driver_fault(volatile joint_safety_t *s);
void joint_safety_adc_fault(volatile joint_safety_t *s);
void joint_safety_disarm(volatile joint_safety_t *s);
/* Tick once per active current IRQ; refresh atomically with valid angle. */
void joint_safety_encoder_tick(volatile joint_safety_t *s, uint32_t limit_cycles);
void joint_safety_encoder_refresh(volatile joint_safety_t *s);
#endif

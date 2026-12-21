#include "joint_safety.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
    joint_safety_t a, b;
    unsigned i;
    joint_safety_init(&a);
    joint_safety_encoder_tick(&a, 125u);
    assert(a.state == JOINT_SAFE_DISABLED && a.encoder_age_cycles == 0u);
    assert(joint_safety_arm(&a, 2048u, 2048u, 248u, 2u, 0u));
    for (i = 0; i < 124u; ++i) joint_safety_encoder_tick(&a, 125u);
    assert(a.state == JOINT_SAFE_READY && a.encoder_age_cycles == 124u);
    joint_safety_encoder_refresh(&a);
    assert(a.encoder_age_cycles == 0u);
    for (i = 0; i < 125u; ++i) joint_safety_encoder_tick(&a, 125u);
    assert(a.state == JOINT_SAFE_FAULT && a.fault == JOINT_FAULT_ENCODER);
    for (i = 0; i < 1000u; ++i) joint_safety_encoder_tick(&a, 125u);
    joint_safety_encoder_refresh(&a);
    joint_safety_sample(&a, 2048u, 2048u, 1u);
    assert(a.state == JOINT_SAFE_FAULT && a.fault == JOINT_FAULT_ENCODER);
    assert(a.encoder_age_cycles == 125u);
    joint_safety_disarm(&a);
    assert(!joint_safety_arm(&a, 2048u, 2048u, 248u, 2u, 0u));
    joint_safety_init(&b);
    assert(joint_safety_arm(&b, 2048u, 2048u, 248u, 2u, 0u));
    assert(b.encoder_age_cycles == 0u && b.state == JOINT_SAFE_READY);
    joint_safety_encoder_tick(&b, 0u);
    assert(b.fault == JOINT_FAULT_CONFIG);
    joint_safety_init(&b);
    assert(joint_safety_arm(&b, 2048u, 2048u, 248u, 2u, 0u));
    joint_safety_driver_fault(&b);
    joint_safety_encoder_tick(&b, 125u);
    assert(b.fault == JOINT_FAULT_DRIVER);
    puts("Encoder watchdog tests passed");
    return 0;
}

#include "joint_safety.h"
#include <assert.h>
#include <stdint.h>

int main(void)
{
    joint_safety_t s;
    joint_safety_init(&s);
    assert(!joint_safety_arm(&s, 2045, 2045, 0, 10, 0));
    assert(s.state == JOINT_SAFE_FAULT && s.fault == JOINT_FAULT_CONFIG);
    joint_safety_init(&s);
    assert(joint_safety_arm(&s, 2045, 2045, 100, 10, 0));
    joint_safety_sample(&s, 2095, 1995, 1);
    assert(s.state == JOINT_SAFE_READY);
    joint_safety_sample(&s, 2100, 2100, 2); /* reconstructed third phase > limit */
    assert(s.state == JOINT_SAFE_FAULT && s.fault == JOINT_FAULT_CURRENT);
    joint_safety_disarm(&s);
    assert(!joint_safety_arm(&s, 2045, 2045, 100, 10, 3));
    joint_safety_init(&s);
    assert(joint_safety_arm(&s, 2045, 2045, 100, 10, UINT32_MAX - 3));
    joint_safety_sample(&s, 2045, 2045, 3); /* tick wraps */
    assert(s.state == JOINT_SAFE_READY);
    joint_safety_check_timeout(&s, 14);
    assert(s.fault == JOINT_FAULT_TIMEOUT);
    joint_safety_init(&s);
    assert(joint_safety_arm(&s, 2045, 2045, 100, 10, 0));
    joint_safety_sample(&s, 0, 2045, 1);
    assert(s.fault == JOINT_FAULT_ADC);
    joint_safety_init(&s);
    assert(joint_safety_arm(&s, 2045, 2045, 100, 10, 0));
    joint_safety_driver_fault(&s);
    assert(s.fault == JOINT_FAULT_DRIVER);
    return 0;
}

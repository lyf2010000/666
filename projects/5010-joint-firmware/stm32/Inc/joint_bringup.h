#ifndef JOINT_BRINGUP_H
#define JOINT_BRINGUP_H

#include <stdint.h>

void JointBringup_Init(void);
void JointBringup_Poll(void);
void JointBringup_OnUsbPacket(const uint8_t *data, uint32_t length);
void JointBringup_OnFault(uint16_t pin);

#endif

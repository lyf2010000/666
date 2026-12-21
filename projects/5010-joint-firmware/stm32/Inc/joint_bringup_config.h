#ifndef JOINT_BRINGUP_CONFIG_H
#define JOINT_BRINGUP_CONFIG_H

/* Keep locked until actual phase-output continuity, gate PWM/dead time,
 * current gain/polarity and shutdown have been validated on this board.
 * Software checks cannot certify the damaged power stage. */
#define JOINT_POWER_STAGE_VALIDATED 1
/* Keep legacy open-loop/alignment commands disabled; CALDUAL is explicit. */
#define JOINT_ALLOW_LEGACY_ALIGNMENT 0
#define JOINT_ALLOW_OPEN_LOOP_TEST JOINT_POWER_STAGE_VALIDATED
/* About 4.0 A peak at nominal 3.3 V / 1 milliohm / gain 50; provisional,
 * NOT a calibrated current threshold or hardware short-circuit protection. */
#define JOINT_TRIAL_CURRENT_COUNTS 248u

/* Bench-test parameters for the two 5010 joint motors. Motor 2 may need the
 * opposite electrical direction after the mechanical mounting is verified. */
#define JOINT_M1_ELECTRICAL_HZ 6.0f
#define JOINT_M2_ELECTRICAL_HZ 6.0f
#define JOINT_M1_MODULATION 0.018f
#define JOINT_M2_MODULATION 0.018f
#define JOINT_M1_DIRECTION 1.0f
#define JOINT_M2_DIRECTION 1.0f
#define JOINT_TEST_DURATION_MS 3000u
#define JOINT_MAX_MODULATION 0.06f
#define JOINT_MAX_DURATION_MS 10000u
#define JOINT_DRIVER_WAKE_MS 20u
#define JOINT_DIAGNOSTIC_PERIOD_MS 250u

/* Must match TIM1/TIM8 Period in tim.c and the final CubeMX .ioc. */
#define JOINT_PWM_PERIOD_TICKS 3400u

/* Nominal 5 ms at 25 kHz; provisional bench limit, not certified timing. */
#define JOINT_ENCODER_TIMEOUT_CYCLES 125u

/* Bench output commands only; legacy commands remain motor-shaft units. */
#define JOINT_GEAR_RATIO 8.0f
#define JOINT_OUTPUT_POSITION_LIMIT_DEG 5.0f
#define JOINT_OUTPUT_SPEED_LIMIT_RPM 7.5f
#define JOINT_OUTPUT_ACCEL_RPM_PER_S 3.0f
#define JOINT_OUTPUT_LINK_TIMEOUT_MS 500u
/* Motor-derived session cutoff, armed by JZ1/JZ2, not a physical endstop. */
#define JOINT_OUTPUT_TRAVEL_LIMIT_DEG 10.0f

#endif

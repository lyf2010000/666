#ifndef JOINT_BRINGUP_CONFIG_H
#define JOINT_BRINGUP_CONFIG_H

/* Diagnostic only. The earlier open-loop path has not been validated and
 * lacks working phase-current protection and wake fault handling. */
#define JOINT_ALLOW_OPEN_LOOP_TEST 0
#if JOINT_ALLOW_OPEN_LOOP_TEST
#error                                                                                             \
    "Motor drive unavailable: implement and validate current protection, wake handling and PWM before enabling."
#endif

/* Bench-test parameters for the two 5010 joint motors. Motor 2 may need the
 * opposite electrical direction after the mechanical mounting is verified. */
#define JOINT_M1_ELECTRICAL_HZ 1.5f
#define JOINT_M2_ELECTRICAL_HZ 1.5f
#define JOINT_M1_MODULATION 0.02f
#define JOINT_M2_MODULATION 0.02f
#define JOINT_M1_DIRECTION 1.0f
#define JOINT_M2_DIRECTION 1.0f
#define JOINT_TEST_DURATION_MS 1500u
#define JOINT_MAX_MODULATION 0.05f
#define JOINT_MAX_DURATION_MS 2000u
#define JOINT_DRIVER_WAKE_MS 20u
#define JOINT_DIAGNOSTIC_PERIOD_MS 250u

/* Must match TIM1/TIM8 Period in tim.c and the final CubeMX .ioc. */
#define JOINT_PWM_PERIOD_TICKS 4250u

#endif

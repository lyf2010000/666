#include "joint_bringup.h"
#include "joint_bringup_config.h"
#include "main.h"
#include "spi.h"
#include "adc.h"
#include "tim.h"
#include "usbd_cdc_if.h"
#include "Sguan_Math.h"
#include "joint_safety.h"
#include "joint_output_command.h"
#include "joint_calibration_record.h"
static uint16_t cal_ram_zero[2];
static uint8_t cal_ram_valid;
static volatile uint32_t joint_cmd_rejected;
static volatile float joint_origin_motor_deg[2];
static volatile uint8_t joint_zero_pending, joint_limit_armed;
#include <stdio.h>
#include <string.h>

static volatile uint8_t request; /* 1=GO1, 2=GO2, 3=STOP */
static volatile uint8_t fault_latched;
static volatile uint8_t driver_diagnostic_active;
static char report_line[240];
static uint16_t drv_status[2][6];
static uint8_t drv_result[2];
static uint8_t drv_enable_read[2], drv_fault_read[2], drv_latch_read[2];
static uint16_t adc_diag[5];
static uint8_t adc_diag_result;
static uint8_t injected_result;
static uint16_t injected_values[4];
static uint16_t injected_min[4], injected_max[4], injected_count[2];
static volatile joint_safety_t safety_test[2];
static volatile uint8_t spin_active, spin_stop;
static const volatile uint8_t power_stage_validated = JOINT_POWER_STAGE_VALIDATED;
static uint8_t spin_result; /* 1=hardware lock, 2=precheck, 3=fault, 4=STOP, 5=completed, 6=axis blocked */
static uint8_t spin_phase_sel; /* 0=all, 1=U, 2=V, 3=W */
static uint8_t spin_axis; /* 0=M1, 1=M2 */
static uint16_t spin_drv_regs[6];
static uint8_t cal_mode, cal_result, cal_ok;
static uint16_t cal_zero_raw, cal_end_raw;
static int32_t cal_delta_counts;
static volatile int16_t cal_min_da, cal_max_da, cal_min_db, cal_max_db;
static volatile uint8_t cal_track_peak;
static int16_t cal_align_da, cal_align_db;

/* SguanFOC closed-loop Id/Iq current-loop & position-loop state */
#define FOC_CURRENT_A_PER_COUNT (3.3f / 4096.0f / (0.001f * 50.0f))
#define FOC_M1_POLE_PAIRS 7.0f
#define FOC_M2_POLE_PAIRS 7.0f
#define FOC_M1_ENC_DIR (1.0f)
#define FOC_M2_ENC_DIR (-1.0f)
#define FOC_MAX_MOD 0.045f
#define FOC_KP_MOD_PER_A 0.015f
#define FOC_KI_MOD_PER_A_STEP 0.0004f
#define FOC_IQ_TARGET_A 0.35f
#define FOC_IQ_POS_LIMIT_A 0.45f
#define FOC_POS_KP_A_PER_COUNT 0.0004f
#define FOC_DURATION_MS 4000u
#define FOC_VEL_KP_A_PER_RPM 0.004f
#define FOC_VEL_KI_A_PER_RPM_STEP 0.0004f
#define FOC_IQ_VEL_LIMIT_A 0.50f
static volatile uint8_t foc_active, foc_mode, foc_result, foc_pos_mode; /* 0=CUR, 1=POS, 2=VEL, 3=LIVE, 4=DUAL */
static volatile uint8_t dual_active, dual_submode[2];
static volatile uint8_t dual_output_speed_mode[2];
static volatile uint8_t dual_algo; /* 0=FREE, 1=SYNC, 2=HAPTIC, 3=SPRING, 4=DETENT, 5=WAVE */
static volatile float dual_target[2];
static volatile uint8_t foc_axis_on[2];
static volatile float d_theta_e[2], d_omega_e[2], d_id_ref[2], d_iq_ref[2], d_int_d[2], d_int_q[2];
static volatile float d_id_filt[2], d_iq_filt[2], d_vd_out[2], d_vq_out[2];
static volatile float d_id_lpf[2], d_iq_lpf[2];
static volatile uint32_t d_isr_cycles[2];
static uint16_t d_zero_e[2], d_end_e[2];
static float d_vel_rpm[2];
static uint8_t dual_result, dual_err;
static volatile uint8_t dual_end_pending;
static volatile uint8_t dual_hold_mask; /* bit0=latch M1 deg, bit1=latch M2 deg */
static char usb_rx_line[40];
static uint8_t usb_rx_len;
static volatile uint8_t live_submode; /* 0=T(Iq), 1=P(deg), 2=V(rpm) */
static volatile float live_target;
static volatile uint32_t live_last_cmd_ms;
static volatile float foc_theta_e, foc_iq_ref, foc_id_ref;
static volatile float foc_int_d, foc_int_q;
static volatile float foc_id_filt, foc_iq_filt, foc_vd_out, foc_vq_out;
static uint16_t foc_start_e, foc_end_e, foc_zero_e;
static int32_t foc_pos_target, foc_pos_err;
static int32_t foc_pos_err_snap[3];
static float foc_vel_rpm, foc_vel_snap[3];
static volatile uint32_t foc_isr_cycles;
static float foc_id_snap[3], foc_iq_snap[3], foc_vq_snap[3];
static uint8_t spin_stage; /* 1=inj, 2=arm, 3=irq_wait, 4=wake, 5=drv_chk, 6=moe_on, 7=run */
static uint8_t spin_nfault_pin;
static uint8_t spin_nfault_after_delay;
static uint8_t spin_fault_flags; /* bit0=safety_fault, bit1=fault_latched, bit2=nfault_low_poll, bit3=timeout */
static volatile uint8_t safety_test_active, safety_test_inject, safety_fault_seen;
static volatile uint32_t safety_irq_count[2];
static uint8_t safety_test_result;

/* Diagnostic only: single regular conversions with gate drivers and PWM off.
 * The controller must be reinitialized before using its injected ADC groups. */
static HAL_StatusTypeDef adc_sample(ADC_HandleTypeDef *adc, uint32_t channel, uint16_t *out)
{
    ADC_ChannelConfTypeDef config = {0};
    uint32_t sum = 0;
    uint8_t i;
    config.Channel = channel;
    config.Rank = ADC_REGULAR_RANK_1;
    config.SamplingTime = ADC_SAMPLETIME_47CYCLES_5;
    config.SingleDiff = ADC_SINGLE_ENDED;
    config.OffsetNumber = ADC_OFFSET_NONE;
    if (HAL_ADC_ConfigChannel(adc, &config) != HAL_OK)
        return HAL_ERROR;
    for (i = 0; i < 17; ++i)
    {
        if (HAL_ADC_Start(adc) != HAL_OK)
            return HAL_ERROR;
        if (HAL_ADC_PollForConversion(adc, 20) != HAL_OK)
        {
            (void)HAL_ADC_Stop(adc);
            return HAL_ERROR;
        }
        if (i != 0)
            sum += HAL_ADC_GetValue(adc);
        else
            (void)HAL_ADC_GetValue(adc);
        if (HAL_ADC_Stop(adc) != HAL_OK)
            return HAL_ERROR;
    }
    *out = (uint16_t)(sum / 16u);
    return HAL_OK;
}

/* DRV8320S: read-only SPI transaction, 16-bit command, mode 1. */
static HAL_StatusTypeDef drv_read(GPIO_TypeDef *port, uint16_t pin, uint8_t reg, uint16_t *value)
{
    uint16_t tx = (uint16_t)(0x8000u | ((uint16_t)reg << 11));
    uint16_t rx = 0;
    HAL_StatusTypeDef rc;
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
    rc = HAL_SPI_TransmitReceive(&hspi2, (uint8_t *)&tx, (uint8_t *)&rx, 1, 10);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
    *value = (uint16_t)(rx & 0x07ffu);
    return rc;
}

static uint8_t mt6701_crc_ok(const uint8_t frame[3])
{
    uint8_t crc = 0;
    uint8_t i, bit;
    for (i = 0; i < 3; ++i)
    {
        crc ^= frame[i];
        for (bit = 0; bit < 8; ++bit)
            crc = (uint8_t)((crc & 0x80u) ? (crc << 1) ^ 0x0cu : crc << 1);
    }
    return (uint8_t)(crc == 0u);
}

static void stop_outputs(void)
{
    HAL_GPIO_WritePin(M1_DRV_EN_GPIO_Port, M1_DRV_EN_Pin, GPIO_PIN_RESET);
    HAL_GPIO_WritePin(M2_DRV_EN_GPIO_Port, M2_DRV_EN_Pin, GPIO_PIN_RESET);
    TIM1->BDTR &= ~TIM_BDTR_MOE;
    TIM8->BDTR &= ~TIM_BDTR_MOE;
}

/* Shared sampling path: synthetic overcurrent is enabled only by SFT/SF2.
 * The motor candidate uses measured samples without substitution. */
void HAL_ADCEx_InjectedConvCpltCallback(ADC_HandleTypeDef *adc)
{
    uint8_t idx;
    uint16_t a, b;
    if (!safety_test_active)
        return;
    if (adc->Instance == ADC1)
    {
        if (!(ADC2->ISR & ADC_ISR_JEOS))
        {
            joint_safety_adc_fault(&safety_test[adc->Instance == ADC1 ? 0 : 1]);
            safety_fault_seen = 1;
            stop_outputs();
            return;
        }
        idx = 0;
        a = (uint16_t)ADC1->JDR1;
        b = (uint16_t)ADC2->JDR1;
        ADC2->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
    }
    else if (adc->Instance == ADC3)
    {
        if (!(ADC4->ISR & ADC_ISR_JEOS))
        {
            joint_safety_adc_fault(&safety_test[adc->Instance == ADC1 ? 0 : 1]);
            safety_fault_seen = 1;
            stop_outputs();
            return;
        }
        idx = 1;
        a = (uint16_t)ADC3->JDR1;
        b = (uint16_t)ADC4->JDR1;
        ADC4->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
    }
    else
        return;
    ++safety_irq_count[idx];
    if (safety_test_inject == (uint8_t)(idx + 1u))
    {
        a = (uint16_t)(safety_test[idx].offset_a + safety_test[idx].max_delta_counts + 1u);
        safety_test_inject = 0;
    }
    if (cal_track_peak && idx == spin_axis)
    {
        int16_t da = (int16_t)((int32_t)a - (int32_t)safety_test[idx].offset_a);
        int16_t db = (int16_t)((int32_t)b - (int32_t)safety_test[idx].offset_b);
        if (da < cal_min_da) cal_min_da = da;
        if (da > cal_max_da) cal_max_da = da;
        if (db < cal_min_db) cal_min_db = db;
        if (db > cal_max_db) cal_max_db = db;
    }
    joint_safety_sample(&safety_test[idx], a, b, HAL_GetTick());
    if (safety_test[idx].state == JOINT_SAFE_FAULT)
    {
        safety_fault_seen = 1;
        stop_outputs();
        return;
    }
    if ((dual_active && foc_axis_on[idx]) || (foc_active && idx == spin_axis))
    {
        joint_safety_encoder_tick(&safety_test[idx], JOINT_ENCODER_TIMEOUT_CYCLES);
        if (safety_test[idx].state != JOINT_SAFE_READY)
        {
            safety_fault_seen = 1;
            stop_outputs();
            return;
        }
    }
    if (dual_active && foc_axis_on[idx])
    {
        TIM_TypeDef *tinst = (idx == 1u) ? TIM8 : TIM1;
        SguanQ ia = (SguanQ)((int32_t)a - (int32_t)safety_test[idx].offset_a) * FOC_CURRENT_A_PER_COUNT;
        SguanQ ib = (SguanQ)((int32_t)b - (int32_t)safety_test[idx].offset_b) * FOC_CURRENT_A_PER_COUNT;
        SguanQ i_alpha, i_beta, i_d, i_q, sn, cs, err_d, err_q, ud, uq, u_alpha, u_beta, du, dv, dw;
        const float max_m = 0.16f; /* up to ~1200 RPM on 6S (~25V) */
        {
            float th = d_theta_e[idx] + d_omega_e[idx] * 0.00004f;
            if (th >= 6.2831853f) th -= 6.2831853f;
            if (th < 0.0f) th += 6.2831853f;
            d_theta_e[idx] = th;
        }
        math_clarke0(&i_alpha, &i_beta, ia, ib);
        math_sin_cos(d_theta_e[idx], &sn, &cs);
        math_park(&i_d, &i_q, i_alpha, i_beta, sn, cs);
        d_id_lpf[idx] += 0.50f * (i_d - d_id_lpf[idx]);
        d_iq_lpf[idx] += 0.50f * (i_q - d_iq_lpf[idx]);
        err_d = d_id_ref[idx] - d_id_lpf[idx];
        err_q = d_iq_ref[idx] - d_iq_lpf[idx];
        d_int_d[idx] = math_limit(d_int_d[idx] + FOC_KI_MOD_PER_A_STEP * err_d, max_m, -max_m);
        d_int_q[idx] = math_limit(d_int_q[idx] + FOC_KI_MOD_PER_A_STEP * err_q, max_m, -max_m);
        ud = math_limit(FOC_KP_MOD_PER_A * err_d + d_int_d[idx], max_m, -max_m);
        uq = math_limit(FOC_KP_MOD_PER_A * err_q + d_int_q[idx], max_m, -max_m);
        math_ipark(&u_alpha, &u_beta, ud, uq, sn, cs);
        (void)math_svpwm(u_alpha, u_beta, &du, &dv, &dw);
        if (du >= 0.0f && du <= 1.0f && dv >= 0.0f && dv <= 1.0f && dw >= 0.0f && dw <= 1.0f)
        {
            tinst->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
            tinst->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
            tinst->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
        }
        d_id_filt[idx] += 0.05f * (i_d - d_id_filt[idx]);
        d_iq_filt[idx] += 0.05f * (i_q - d_iq_filt[idx]);
        d_vd_out[idx] = ud;
        d_vq_out[idx] = uq;
        ++d_isr_cycles[idx];
    }
    else if (foc_active && idx == spin_axis)
    {
        TIM_TypeDef *tinst = (idx == 1u) ? TIM8 : TIM1;
        SguanQ ia = (SguanQ)((int32_t)a - (int32_t)safety_test[idx].offset_a) * FOC_CURRENT_A_PER_COUNT;
        SguanQ ib = (SguanQ)((int32_t)b - (int32_t)safety_test[idx].offset_b) * FOC_CURRENT_A_PER_COUNT;
        SguanQ i_alpha, i_beta, i_d, i_q, sn, cs, err_d, err_q, ud, uq, u_alpha, u_beta, du, dv, dw;
        math_clarke0(&i_alpha, &i_beta, ia, ib);
        math_sin_cos(foc_theta_e, &sn, &cs);
        math_park(&i_d, &i_q, i_alpha, i_beta, sn, cs);
        err_d = foc_id_ref - i_d;
        err_q = foc_iq_ref - i_q;
        foc_int_d = math_limit(foc_int_d + FOC_KI_MOD_PER_A_STEP * err_d, FOC_MAX_MOD, -FOC_MAX_MOD);
        foc_int_q = math_limit(foc_int_q + FOC_KI_MOD_PER_A_STEP * err_q, FOC_MAX_MOD, -FOC_MAX_MOD);
        ud = math_limit(FOC_KP_MOD_PER_A * err_d + foc_int_d, FOC_MAX_MOD, -FOC_MAX_MOD);
        uq = math_limit(FOC_KP_MOD_PER_A * err_q + foc_int_q, FOC_MAX_MOD, -FOC_MAX_MOD);
        math_ipark(&u_alpha, &u_beta, ud, uq, sn, cs);
        (void)math_svpwm(u_alpha, u_beta, &du, &dv, &dw);
        if (du >= 0.0f && du <= 1.0f && dv >= 0.0f && dv <= 1.0f && dw >= 0.0f && dw <= 1.0f)
        {
            tinst->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
            tinst->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
            tinst->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
        }
        foc_id_filt += 0.05f * (i_d - foc_id_filt);
        foc_iq_filt += 0.05f * (i_q - foc_iq_filt);
        foc_vd_out = ud;
        foc_vq_out = uq;
        ++foc_isr_cycles;
    }
}

/* Exercise hardware timer-triggered injected sampling with both gate drivers
 * disabled. No PWM channel is started and both MOE bits remain cleared. */
static void read_injected_diagnostics(void)
{
    uint32_t start;
    uint32_t sum[4] = {0, 0, 0, 0};
    uint8_t i;
    stop_outputs();
    injected_result = 4;
    for (i = 0; i < 4; ++i)
    {
        injected_min[i] = 4095;
        injected_max[i] = 0;
    }
    injected_count[0] = injected_count[1] = 0;
    if (adc_diag_result != 0)
        return; /* ADC regular diagnostic needs reboot */
    if (HAL_ADCEx_Calibration_Start(&hadc1, ADC_SINGLE_ENDED) != HAL_OK ||
        HAL_ADCEx_Calibration_Start(&hadc2, ADC_SINGLE_ENDED) != HAL_OK ||
        HAL_ADCEx_Calibration_Start(&hadc3, ADC_SINGLE_ENDED) != HAL_OK ||
        HAL_ADCEx_Calibration_Start(&hadc4, ADC_SINGLE_ENDED) != HAL_OK)
        goto finish;
    if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK || HAL_ADCEx_InjectedStart(&hadc1) != HAL_OK ||
        HAL_ADCEx_InjectedStart(&hadc4) != HAL_OK || HAL_ADCEx_InjectedStart(&hadc3) != HAL_OK)
        goto finish;
    if (HAL_TIM_Base_Start(&htim8) != HAL_OK || HAL_TIM_Base_Start(&htim1) != HAL_OK)
        goto finish;
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 100u && (injected_count[0] < 128u || injected_count[1] < 128u))
    {
        if (injected_count[0] < 128u && (ADC1->ISR & ADC_ISR_JEOS) && (ADC2->ISR & ADC_ISR_JEOS))
        {
            uint16_t v[2] = {(uint16_t)ADC1->JDR1, (uint16_t)ADC2->JDR1};
            ADC1->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
            ADC2->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
            for (i = 0; i < 2; ++i)
            {
                sum[i] += v[i];
                if (v[i] < injected_min[i])
                    injected_min[i] = v[i];
                if (v[i] > injected_max[i])
                    injected_max[i] = v[i];
            }
            ++injected_count[0];
        }
        if (injected_count[1] < 128u && (ADC3->ISR & ADC_ISR_JEOS) && (ADC4->ISR & ADC_ISR_JEOS))
        {
            uint16_t v[2] = {(uint16_t)ADC3->JDR1, (uint16_t)ADC4->JDR1};
            ADC3->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
            ADC4->ISR = ADC_ISR_JEOS | ADC_ISR_JEOC;
            for (i = 0; i < 2; ++i)
            {
                sum[i + 2] += v[i];
                if (v[i] < injected_min[i + 2])
                    injected_min[i + 2] = v[i];
                if (v[i] > injected_max[i + 2])
                    injected_max[i + 2] = v[i];
            }
            ++injected_count[1];
        }
    }
    for (i = 0; i < 4; ++i)
        if (injected_count[i / 2])
            injected_values[i] = (uint16_t)(sum[i] / injected_count[i / 2]);
    injected_result =
        (uint8_t)((injected_count[0] == 128u ? 1u : 0u) | (injected_count[1] == 128u ? 2u : 0u));
finish:
    (void)HAL_TIM_Base_Stop(&htim1);
    (void)HAL_TIM_Base_Stop(&htim8);
    (void)HAL_ADCEx_InjectedStop(&hadc1);
    (void)HAL_ADCEx_InjectedStop(&hadc2);
    (void)HAL_ADCEx_InjectedStop(&hadc3);
    (void)HAL_ADCEx_InjectedStop(&hadc4);
    stop_outputs();
}

static void run_safety_diagnostic(uint8_t axis)
{
    uint32_t start;
    safety_test_result = 1; /* failed unless every phase below succeeds */
    stop_outputs();
    read_injected_diagnostics();
    if (injected_result != 3u)
        return;
    joint_safety_init(&safety_test[0]);
    joint_safety_init(&safety_test[1]);
    if (!joint_safety_arm(&safety_test[0], injected_values[0], injected_values[1], 100, 100,
                          HAL_GetTick()) ||
        !joint_safety_arm(&safety_test[1], injected_values[2], injected_values[3], 100, 100,
                          HAL_GetTick()))
        return;
    safety_irq_count[0] = safety_irq_count[1] = 0;
    safety_fault_seen = 0;
    safety_test_inject = 0;
    safety_test_active = 1;
    if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK || HAL_ADCEx_InjectedStart_IT(&hadc1) != HAL_OK ||
        HAL_ADCEx_InjectedStart(&hadc4) != HAL_OK || HAL_ADCEx_InjectedStart_IT(&hadc3) != HAL_OK ||
        HAL_TIM_Base_Start(&htim8) != HAL_OK || HAL_TIM_Base_Start(&htim1) != HAL_OK)
        goto done;
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 100u &&
           (safety_irq_count[0] < 128u || safety_irq_count[1] < 128u) && !safety_fault_seen)
    {
    }
    if (safety_irq_count[0] < 128u || safety_irq_count[1] < 128u ||
        safety_test[0].state != JOINT_SAFE_READY || safety_test[1].state != JOINT_SAFE_READY)
        goto done;
    safety_test_inject = (uint8_t)(axis + 1u);
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 100u && !safety_fault_seen)
    {
    }
    safety_test_active = 0;
    if (safety_test[axis].state == JOINT_SAFE_FAULT &&
        safety_test[axis].fault == JOINT_FAULT_CURRENT && !(TIM1->BDTR & TIM_BDTR_MOE) &&
        !(TIM8->BDTR & TIM_BDTR_MOE) &&
        HAL_GPIO_ReadPin(M1_DRV_EN_GPIO_Port, M1_DRV_EN_Pin) == GPIO_PIN_RESET &&
        HAL_GPIO_ReadPin(M2_DRV_EN_GPIO_Port, M2_DRV_EN_Pin) == GPIO_PIN_RESET)
        safety_test_result = 2;
done:
    safety_test_active = 0;
    stop_outputs();
    (void)HAL_TIM_Base_Stop(&htim1);
    (void)HAL_TIM_Base_Stop(&htim8);
    (void)HAL_ADCEx_InjectedStop_IT(&hadc1);
    (void)HAL_ADCEx_InjectedStop_IT(&hadc3);
    (void)HAL_ADCEx_InjectedStop(&hadc2);
    (void)HAL_ADCEx_InjectedStop(&hadc4);
}

static void read_adc_diagnostics(void)
{
    ADC_HandleTypeDef *adcs[4] = {&hadc1, &hadc2, &hadc3, &hadc4};
    uint8_t i;
    stop_outputs();
    adc_diag_result = 2u;
    for (i = 0; i < 4; ++i)
    {
        adcs[i]->Init.ScanConvMode = ADC_SCAN_DISABLE;
        adcs[i]->Init.NbrOfConversion = 1;
        adcs[i]->Init.EOCSelection = ADC_EOC_SINGLE_CONV;
        adcs[i]->Init.DMAContinuousRequests = DISABLE;
        if (HAL_ADC_Init(adcs[i]) != HAL_OK ||
            HAL_ADCEx_Calibration_Start(adcs[i], ADC_SINGLE_ENDED) != HAL_OK)
            return;
    }
    if (adc_sample(&hadc1, ADC_CHANNEL_1, &adc_diag[0]) != HAL_OK ||
        adc_sample(&hadc2, ADC_CHANNEL_2, &adc_diag[1]) != HAL_OK ||
        adc_sample(&hadc3, ADC_CHANNEL_12, &adc_diag[2]) != HAL_OK ||
        adc_sample(&hadc4, ADC_CHANNEL_1, &adc_diag[3]) != HAL_OK ||
        adc_sample(&hadc1, ADC_CHANNEL_3, &adc_diag[4]) != HAL_OK)
        return;
    adc_diag_result = 1u;
}

static void read_drivers(void)
{
    GPIO_TypeDef *cs_port[2] = {M1_DRV_CS_GPIO_Port, M2_DRV_CS_GPIO_Port};
    uint16_t cs_pin[2] = {M1_DRV_CS_Pin, M2_DRV_CS_Pin};
    GPIO_TypeDef *en_port[2] = {M1_DRV_EN_GPIO_Port, M2_DRV_EN_GPIO_Port};
    uint16_t en_pin[2] = {M1_DRV_EN_Pin, M2_DRV_EN_Pin};
    GPIO_TypeDef *flt_port[2] = {M1_DRV_NFAULT_GPIO_Port, M2_DRV_NFAULT_GPIO_Port};
    uint16_t flt_pin[2] = {M1_DRV_NFAULT_Pin, M2_DRV_NFAULT_Pin};
    uint8_t i, j;
    static const uint8_t regs[6] = {0, 1, 2, 3, 4, 5};
    stop_outputs();
    driver_diagnostic_active = 1;
    for (i = 0; i < 2; ++i)
    {
        drv_result[i] = 1;
        fault_latched = 0;
        HAL_GPIO_WritePin(en_port[i], en_pin[i], GPIO_PIN_SET);
        HAL_Delay(20);
        drv_enable_read[i] = (uint8_t)HAL_GPIO_ReadPin(en_port[i], en_pin[i]);
        drv_fault_read[i] = (uint8_t)HAL_GPIO_ReadPin(flt_port[i], flt_pin[i]);
        drv_latch_read[i] = fault_latched;
        for (j = 0; j < 6; ++j)
        {
            if (drv_read(cs_port[i], cs_pin[i], regs[j], &drv_status[i][j]) != HAL_OK)
                drv_result[i] = 2;
        }
        HAL_GPIO_WritePin(en_port[i], en_pin[i], GPIO_PIN_RESET);
        HAL_Delay(10);
    }
    stop_outputs();
    driver_diagnostic_active = 0;
}

static HAL_StatusTypeDef read_encoder(SPI_HandleTypeDef *spi, GPIO_TypeDef *port, uint16_t pin,
                                      uint16_t *angle, uint8_t *status)
{
    uint8_t tx[3] = {0xff, 0xff, 0xff};
    uint8_t rx[3] = {0};
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_RESET);
    HAL_StatusTypeDef result = HAL_SPI_TransmitReceive(spi, tx, rx, 3, 10);
    HAL_GPIO_WritePin(port, pin, GPIO_PIN_SET);
    if (result == HAL_OK)
    {
        uint32_t frame = ((uint32_t)rx[0] << 16) | ((uint32_t)rx[1] << 8) | rx[2];
        *angle = (uint16_t)((frame >> 10) & 0x3fffu);
        *status = (uint8_t)((frame >> 6) & 0x0fu);
        if (!mt6701_crc_ok(rx))
            return HAL_ERROR;
    }
    return result;
}

/* Single M1 bench candidate. Hardware validation gate defaults to locked.
 * No automatic retry: each run requires a new GO1 command. */
static void spin_once(uint8_t motor)
{
    uint32_t start, now, primask;
    float angle = 0.0f;
    uint16_t reg0, reg1, mode;
    TIM_HandleTypeDef *tim = (motor == 2u) ? &htim8 : &htim1;
    GPIO_TypeDef *cs_port = (motor == 2u) ? M2_DRV_CS_GPIO_Port : M1_DRV_CS_GPIO_Port;
    uint16_t cs_pin = (motor == 2u) ? M2_DRV_CS_Pin : M1_DRV_CS_Pin;
    GPIO_TypeDef *en_port = (motor == 2u) ? M2_DRV_EN_GPIO_Port : M1_DRV_EN_GPIO_Port;
    uint16_t en_pin = (motor == 2u) ? M2_DRV_EN_Pin : M1_DRV_EN_Pin;
    GPIO_TypeDef *flt_port = (motor == 2u) ? M2_DRV_NFAULT_GPIO_Port : M1_DRV_NFAULT_GPIO_Port;
    uint16_t flt_pin = (motor == 2u) ? M2_DRV_NFAULT_Pin : M1_DRV_NFAULT_Pin;
    ADC_HandleTypeDef *adc_m = (motor == 2u) ? &hadc3 : &hadc1;
    ADC_HandleTypeDef *adc_s = (motor == 2u) ? &hadc4 : &hadc2;
    uint8_t idx = (motor == 2u) ? 1u : 0u;
    uint16_t off_a, off_b, min_a, max_a, min_b, max_b;
    float hz = (motor == 2u) ? JOINT_M2_ELECTRICAL_HZ : JOINT_M1_ELECTRICAL_HZ;
    float dir = (motor == 2u) ? JOINT_M2_DIRECTION : JOINT_M1_DIRECTION;
    float mod = (motor == 2u) ? JOINT_M2_MODULATION : JOINT_M1_MODULATION;
    spin_axis = idx;
    spin_result = 2;
    for (reg0 = 0; reg0 < 6u; ++reg0) spin_drv_regs[reg0] = 0;
    spin_stage = 0;
    spin_nfault_pin = 1;
    spin_nfault_after_delay = 1;
    spin_fault_flags = 0;
    stop_outputs();
    if (motor != 1u && motor != 2u) { spin_result = 6; return; }
    if (!power_stage_validated) { spin_result = 1; return; }
    if (adc_diag_result || fault_latched || JOINT_TEST_DURATION_MS > JOINT_MAX_DURATION_MS ||
        mod <= 0.0f || mod > JOINT_MAX_MODULATION ||
        hz <= 0.0f || tim->Instance->ARR != JOINT_PWM_PERIOD_TICKS)
        return;
    spin_active = 1;
    spin_stage = 1;
    read_injected_diagnostics();
    if (injected_result != 3u || spin_stop) goto finish;
    off_a = injected_values[idx * 2u];
    off_b = injected_values[idx * 2u + 1u];
    min_a = injected_min[idx * 2u]; max_a = injected_max[idx * 2u];
    min_b = injected_min[idx * 2u + 1u]; max_b = injected_max[idx * 2u + 1u];
    if (off_a < 1900u || off_a > 2200u || off_b < 1900u || off_b > 2200u ||
        max_a - min_a > 40u || max_b - min_b > 40u) goto finish;
    spin_stage = 2;
    joint_safety_init(&safety_test[idx]);
    if (!joint_safety_arm(&safety_test[idx], off_a, off_b,
                          JOINT_TRIAL_CURRENT_COUNTS, 2u, HAL_GetTick())) goto finish;
    safety_test_inject = 0;
    safety_irq_count[idx] = 0;
    safety_fault_seen = 0;
    safety_test_active = 1;
    spin_stage = 3;
    if (HAL_ADCEx_InjectedStart(adc_s) != HAL_OK ||
        HAL_ADCEx_InjectedStart_IT(adc_m) != HAL_OK ||
        (motor == 2u && HAL_TIM_Base_Start(&htim8) != HAL_OK) ||
        HAL_TIM_Base_Start(&htim1) != HAL_OK) goto finish;
    start = HAL_GetTick();
    while (safety_irq_count[idx] < 128u && !safety_fault_seen && !spin_stop)
        if ((HAL_GetTick() - start) > 20u) goto finish;
    if (safety_fault_seen || spin_stop) goto finish;
    /* Wake with MOE cleared. Ignore only wake-edge latch, then require healthy
     * live nFAULT and fault registers before permitting PWM. */
    spin_stage = 4;
    driver_diagnostic_active = 1;
    HAL_GPIO_WritePin(en_port, en_pin, GPIO_PIN_SET);
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < JOINT_DRIVER_WAKE_MS)
        if (spin_stop || safety_fault_seen) goto finish;
    spin_stage = 5;
    if (drv_read(cs_port, cs_pin, 0, &reg0) != HAL_OK ||
        drv_read(cs_port, cs_pin, 1, &reg1) != HAL_OK ||
        drv_read(cs_port, cs_pin, 2, &mode) != HAL_OK)
        goto finish;
    spin_drv_regs[0] = reg0;
    spin_drv_regs[1] = reg1;
    spin_drv_regs[2] = mode;
    if (reg0 || reg1 || (mode & 0x60u)) goto finish; /* require 6-PWM mode */
    spin_stage = 6;
    primask = __get_PRIMASK(); __disable_irq();
    fault_latched = 0;
    driver_diagnostic_active = 0;
    if (!spin_stop && !safety_fault_seen &&
        HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_SET)
    {
        uint32_t ccer_mask = (TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                              TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
        if (spin_phase_sel == 1u) ccer_mask = TIM_CCER_CC1E | TIM_CCER_CC1NE;
        else if (spin_phase_sel == 2u) ccer_mask = TIM_CCER_CC2E | TIM_CCER_CC2NE;
        else if (spin_phase_sel == 3u) ccer_mask = TIM_CCER_CC3E | TIM_CCER_CC3NE;
        tim->Instance->CCR1 = tim->Instance->CCR2 = tim->Instance->CCR3 = JOINT_PWM_PERIOD_TICKS / 2u;
        tim->Instance->EGR = TIM_EGR_UG;
        tim->Instance->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                                 TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
        tim->Instance->CCER |= ccer_mask;
        tim->Instance->BDTR |= TIM_BDTR_MOE;
        spin_result = 5;
    }
    __set_PRIMASK(primask);
    if (spin_result != 5u) goto finish;
    spin_stage = 7;
    start = now = HAL_GetTick();
    while ((HAL_GetTick() - start) < (spin_phase_sel ? 20u : JOINT_TEST_DURATION_MS))
    {
        uint32_t tick = HAL_GetTick();
        float sn, cs, du, dv, dw;
        joint_safety_check_timeout(&safety_test[idx], tick);
        if (safety_test[idx].state != JOINT_SAFE_READY || safety_fault_seen || fault_latched ||
            HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_RESET)
        {
            if (safety_fault_seen) spin_fault_flags |= 1u;
            if (fault_latched) spin_fault_flags |= 2u;
            if (HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_RESET) spin_fault_flags |= 4u;
            if (safety_test[idx].fault == JOINT_FAULT_TIMEOUT) spin_fault_flags |= 8u;
            spin_result = 3;
            break;
        }
        if (spin_stop) { spin_result = 4; break; }
        if (spin_phase_sel || tick == now) continue;
        angle += 6.2831853f * hz * dir * (float)(tick - now) * 0.001f;
        now = tick;
        if (angle >= 6.2831853f) angle -= 6.2831853f;
        if (angle < 0.0f) angle += 6.2831853f;
        math_sin_cos(angle, &sn, &cs);
        (void)math_svpwm(-mod * sn, mod * cs, &du, &dv, &dw);
        if (!(du >= 0.0f && du <= 1.0f && dv >= 0.0f && dv <= 1.0f && dw >= 0.0f && dw <= 1.0f))
        { spin_result = 3; break; }
        tim->Instance->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
    }
finish:
    TIM1->BDTR &= ~TIM_BDTR_MOE;
    TIM8->BDTR &= ~TIM_BDTR_MOE;
    spin_nfault_pin = (uint8_t)HAL_GPIO_ReadPin(flt_port, flt_pin);
    if (spin_stage >= 5u && HAL_GPIO_ReadPin(en_port, en_pin) == GPIO_PIN_SET)
    {
        uint8_t r;
        for (r = 0; r < 6u; ++r)
            (void)drv_read(cs_port, cs_pin, r, &spin_drv_regs[r]);
        HAL_Delay(2);
        spin_nfault_after_delay = (uint8_t)HAL_GPIO_ReadPin(flt_port, flt_pin);
    }
    stop_outputs();
    if (fault_latched) joint_safety_driver_fault(&safety_test[idx]);
    driver_diagnostic_active = 0;
    safety_test_active = 0;
    tim->Instance->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                             TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
    (void)HAL_TIM_Base_Stop(&htim1);
    (void)HAL_TIM_Base_Stop(&htim8);
    (void)HAL_ADCEx_InjectedStop_IT(adc_m);
    (void)HAL_ADCEx_InjectedStop(adc_s);
    if (spin_stop) spin_result = 4;
    else if (safety_fault_seen || fault_latched) spin_result = 3;
    joint_safety_disarm(&safety_test[idx]);
    spin_active = 0;
    request = 0;
}

static void cal_once(uint8_t motor)
{
    TIM_HandleTypeDef *tim = (motor == 2u) ? &htim8 : &htim1;
    SPI_HandleTypeDef *espi = (motor == 2u) ? &hspi3 : &hspi1;
    GPIO_TypeDef *ecs_port = (motor == 2u) ? ENC2_CS_GPIO_Port : ENC1_CS_GPIO_Port;
    uint16_t ecs_pin = (motor == 2u) ? ENC2_CS_Pin : ENC1_CS_Pin;
    GPIO_TypeDef *cs_port = (motor == 2u) ? M2_DRV_CS_GPIO_Port : M1_DRV_CS_GPIO_Port;
    uint16_t cs_pin = (motor == 2u) ? M2_DRV_CS_Pin : M1_DRV_CS_Pin;
    GPIO_TypeDef *en_port = (motor == 2u) ? M2_DRV_EN_GPIO_Port : M1_DRV_EN_GPIO_Port;
    uint16_t en_pin = (motor == 2u) ? M2_DRV_EN_Pin : M1_DRV_EN_Pin;
    GPIO_TypeDef *flt_port = (motor == 2u) ? M2_DRV_NFAULT_GPIO_Port : M1_DRV_NFAULT_GPIO_Port;
    uint16_t flt_pin = (motor == 2u) ? M2_DRV_NFAULT_Pin : M1_DRV_NFAULT_Pin;
    ADC_HandleTypeDef *adc_m = (motor == 2u) ? &hadc3 : &hadc1;
    ADC_HandleTypeDef *adc_s = (motor == 2u) ? &hadc4 : &hadc2;
    uint8_t idx = (motor == 2u) ? 1u : 0u;
    float mod = 0.032f;
    uint16_t reg0, reg1, mode, prev_e = 0, cur_e = 0;
    uint8_t est = 0;
    uint32_t start, now, last_enc, primask;
    float angle = 0.0f;
    const float target_angle = 4.0f * 6.2831853f; /* 4 electrical revs */
    const float cal_hz = 1.5f;
    spin_axis = idx;
    cal_result = 2;
    cal_ok = 0;
    cal_zero_raw = cal_end_raw = 0;
    cal_delta_counts = 0;
    cal_align_da = cal_align_db = 0;
    cal_min_da = cal_min_db = 32767;
    cal_max_da = cal_max_db = -32768;
    cal_track_peak = 0;
    stop_outputs();
    if (!power_stage_validated) { cal_result = 1; return; }
    if (adc_diag_result || fault_latched || mod <= 0.0f || mod > JOINT_MAX_MODULATION) return;
    spin_active = 1;
    read_injected_diagnostics();
    if (injected_result != 3u || spin_stop) goto cal_finish;
    if (injected_values[idx * 2u] < 1900u || injected_values[idx * 2u] > 2200u ||
        injected_values[idx * 2u + 1u] < 1900u || injected_values[idx * 2u + 1u] > 2200u)
        goto cal_finish;
    joint_safety_init(&safety_test[idx]);
    if (!joint_safety_arm(&safety_test[idx], injected_values[idx * 2u],
                          injected_values[idx * 2u + 1u],
                          JOINT_TRIAL_CURRENT_COUNTS, 2u, HAL_GetTick()))
        goto cal_finish;
    safety_test_inject = 0;
    safety_irq_count[idx] = 0;
    safety_fault_seen = 0;
    safety_test_active = 1;
    if (HAL_ADCEx_InjectedStart(adc_s) != HAL_OK ||
        HAL_ADCEx_InjectedStart_IT(adc_m) != HAL_OK ||
        (motor == 2u && HAL_TIM_Base_Start(&htim8) != HAL_OK) ||
        HAL_TIM_Base_Start(&htim1) != HAL_OK)
        goto cal_finish;
    start = HAL_GetTick();
    while (safety_irq_count[idx] < 128u && !safety_fault_seen && !spin_stop)
        if ((HAL_GetTick() - start) > 20u) goto cal_finish;
    if (safety_fault_seen || spin_stop) goto cal_finish;
    driver_diagnostic_active = 1;
    HAL_GPIO_WritePin(en_port, en_pin, GPIO_PIN_SET);
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < JOINT_DRIVER_WAKE_MS)
        if (spin_stop || safety_fault_seen) goto cal_finish;
    if (drv_read(cs_port, cs_pin, 0, &reg0) != HAL_OK ||
        drv_read(cs_port, cs_pin, 1, &reg1) != HAL_OK ||
        drv_read(cs_port, cs_pin, 2, &mode) != HAL_OK ||
        reg0 || reg1 || (mode & 0x60u))
        goto cal_finish;
    primask = __get_PRIMASK(); __disable_irq();
    fault_latched = 0;
    driver_diagnostic_active = 0;
    if (!spin_stop && !safety_fault_seen && HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_SET)
    {
        tim->Instance->CCR1 = tim->Instance->CCR2 = tim->Instance->CCR3 = JOINT_PWM_PERIOD_TICKS / 2u;
        tim->Instance->EGR = TIM_EGR_UG;
        tim->Instance->CCER |= TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                               TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE;
        tim->Instance->BDTR |= TIM_BDTR_MOE;
        cal_result = 5;
    }
    __set_PRIMASK(primask);
    if (cal_result != 5u) goto cal_finish;
    /* Phase 1: align at electrical angle 0 (Vd = +mod, Vq = 0) for 400ms */
    {
        float du, dv, dw;
        (void)math_svpwm(mod, 0.0f, &du, &dv, &dw);
        tim->Instance->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
    }
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 400u)
    {
        uint32_t tick = HAL_GetTick();
        joint_safety_check_timeout(&safety_test[idx], tick);
        if (safety_test[idx].state != JOINT_SAFE_READY || safety_fault_seen || fault_latched ||
            HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_RESET)
        { cal_result = 3; goto cal_finish; }
        if (spin_stop) { cal_result = 4; goto cal_finish; }
    }
    cal_align_da = (int16_t)((int32_t)(motor == 2u ? ADC3->JDR1 : ADC1->JDR1) - (int32_t)safety_test[idx].offset_a);
    cal_align_db = (int16_t)((int32_t)(motor == 2u ? ADC4->JDR1 : ADC2->JDR1) - (int32_t)safety_test[idx].offset_b);
    if (read_encoder(espi, ecs_port, ecs_pin, &prev_e, &est) != HAL_OK)
        goto cal_finish;
    cal_zero_raw = prev_e;
    cal_track_peak = 1;
    /* Phase 2: sweep 4 full electrical revolutions at 2 Hz */
    start = now = last_enc = HAL_GetTick();
    while (angle < target_angle && (HAL_GetTick() - start) < 3500u)
    {
        uint32_t tick = HAL_GetTick();
        float sn, cs, du, dv, dw;
        joint_safety_check_timeout(&safety_test[idx], tick);
        if (safety_test[idx].state != JOINT_SAFE_READY || safety_fault_seen || fault_latched ||
            HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_RESET)
        { cal_result = 3; goto cal_finish; }
        if (spin_stop) { cal_result = 4; goto cal_finish; }
        if (tick == now) continue;
        angle += 6.2831853f * cal_hz * (float)(tick - now) * 0.001f;
        now = tick;
        if (angle > target_angle) angle = target_angle;
        math_sin_cos(angle, &sn, &cs);
        (void)math_svpwm(mod * cs, mod * sn, &du, &dv, &dw);
        tim->Instance->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
        if ((tick - last_enc) >= 5u)
        {
            last_enc = tick;
            if (read_encoder(espi, ecs_port, ecs_pin, &cur_e, &est) == HAL_OK)
            {
                int32_t d = (int32_t)cur_e - (int32_t)prev_e;
                if (d > 8192) d -= 16384;
                if (d < -8192) d += 16384;
                cal_delta_counts += d;
                prev_e = cur_e;
            }
        }
    }
    if (read_encoder(espi, ecs_port, ecs_pin, &cur_e, &est) == HAL_OK)
    {
        int32_t d = (int32_t)cur_e - (int32_t)prev_e;
        if (d > 8192) d -= 16384;
        if (d < -8192) d += 16384;
        cal_delta_counts += d;
        cal_end_raw = cur_e;
        cal_ok = 1;
    }
cal_finish:
    cal_track_peak = 0;
    stop_outputs();
    driver_diagnostic_active = 0;
    safety_test_active = 0;
    tim->Instance->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                             TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
    (void)HAL_TIM_Base_Stop(&htim1);
    (void)HAL_TIM_Base_Stop(&htim8);
    (void)HAL_ADCEx_InjectedStop_IT(adc_m);
    (void)HAL_ADCEx_InjectedStop(adc_s);
    if (spin_stop) cal_result = 4;
    else if (safety_fault_seen || fault_latched) cal_result = 3;
    joint_safety_disarm(&safety_test[idx]);
    spin_active = 0;
    request = 0;
}

static void foc_once(uint8_t motor, uint8_t pos_mode)
{
    TIM_HandleTypeDef *tim = (motor == 2u) ? &htim8 : &htim1;
    SPI_HandleTypeDef *espi = (motor == 2u) ? &hspi3 : &hspi1;
    GPIO_TypeDef *ecs_port = (motor == 2u) ? ENC2_CS_GPIO_Port : ENC1_CS_GPIO_Port;
    uint16_t ecs_pin = (motor == 2u) ? ENC2_CS_Pin : ENC1_CS_Pin;
    GPIO_TypeDef *cs_port = (motor == 2u) ? M2_DRV_CS_GPIO_Port : M1_DRV_CS_GPIO_Port;
    uint16_t cs_pin = (motor == 2u) ? M2_DRV_CS_Pin : M1_DRV_CS_Pin;
    GPIO_TypeDef *en_port = (motor == 2u) ? M2_DRV_EN_GPIO_Port : M1_DRV_EN_GPIO_Port;
    uint16_t en_pin = (motor == 2u) ? M2_DRV_EN_Pin : M1_DRV_EN_Pin;
    GPIO_TypeDef *flt_port = (motor == 2u) ? M2_DRV_NFAULT_GPIO_Port : M1_DRV_NFAULT_GPIO_Port;
    uint16_t flt_pin = (motor == 2u) ? M2_DRV_NFAULT_Pin : M1_DRV_NFAULT_Pin;
    ADC_HandleTypeDef *adc_m = (motor == 2u) ? &hadc3 : &hadc1;
    ADC_HandleTypeDef *adc_s = (motor == 2u) ? &hadc4 : &hadc2;
    uint8_t idx = (motor == 2u) ? 1u : 0u;
    float pp = (motor == 2u) ? FOC_M2_POLE_PAIRS : FOC_M1_POLE_PAIRS;
    float edir = (motor == 2u) ? FOC_M2_ENC_DIR : FOC_M1_ENC_DIR;
    uint16_t reg0, reg1, mode, enc = 0, prev_enc = 0;
    int32_t unwrapped = 0, vel_prev_unwrapped = 0;
    uint8_t est = 0;
    uint32_t start, elapsed, last_vel_tick = 0, primask;
    float vel_int = 0.0f;
    float two_pi = 6.2831853f;
    spin_axis = idx;
    foc_pos_mode = pos_mode;
    foc_result = 2;
    foc_active = 0;
    foc_id_ref = foc_iq_ref = 0.0f;
    foc_int_d = foc_int_q = 0.0f;
    foc_id_filt = foc_iq_filt = foc_vd_out = foc_vq_out = 0.0f;
    foc_isr_cycles = 0;
    foc_start_e = foc_end_e = foc_zero_e = 0;
    foc_pos_target = 0;
    foc_pos_err = 0;
    foc_vel_rpm = 0.0f;
    {
        uint8_t k;
        for (k = 0; k < 3u; ++k)
        {
            foc_id_snap[k] = foc_iq_snap[k] = foc_vq_snap[k] = 0.0f;
            foc_vel_snap[k] = 0.0f;
            foc_pos_err_snap[k] = 0;
        }
    }
    stop_outputs();
    if (!power_stage_validated || !JOINT_ALLOW_LEGACY_ALIGNMENT) { foc_result = 1; return; }
    if (adc_diag_result) return;
    fault_latched = 0; /* clear stale latch; live DRV + nFAULT + ADC checks still run below */
    spin_active = 1;
    read_injected_diagnostics();
    if (injected_result != 3u || spin_stop) goto foc_finish;
    if (injected_values[idx * 2u] < 1900u || injected_values[idx * 2u] > 2200u ||
        injected_values[idx * 2u + 1u] < 1900u || injected_values[idx * 2u + 1u] > 2200u)
        goto foc_finish;
    joint_safety_init(&safety_test[idx]);
    if (!joint_safety_arm(&safety_test[idx], injected_values[idx * 2u],
                          injected_values[idx * 2u + 1u],
                          JOINT_TRIAL_CURRENT_COUNTS, 2u, HAL_GetTick()))
        goto foc_finish;
    safety_test_inject = 0;
    safety_irq_count[idx] = 0;
    safety_fault_seen = 0;
    safety_test_active = 1;
    if (HAL_ADCEx_InjectedStart(adc_s) != HAL_OK ||
        HAL_ADCEx_InjectedStart_IT(adc_m) != HAL_OK ||
        (motor == 2u && HAL_TIM_Base_Start(&htim8) != HAL_OK) ||
        HAL_TIM_Base_Start(&htim1) != HAL_OK)
        goto foc_finish;
    start = HAL_GetTick();
    while (safety_irq_count[idx] < 128u && !safety_fault_seen && !spin_stop)
        if ((HAL_GetTick() - start) > 20u) goto foc_finish;
    if (safety_fault_seen || spin_stop) goto foc_finish;
    driver_diagnostic_active = 1;
    HAL_GPIO_WritePin(en_port, en_pin, GPIO_PIN_SET);
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < JOINT_DRIVER_WAKE_MS)
        if (spin_stop || safety_fault_seen) goto foc_finish;
    if (drv_read(cs_port, cs_pin, 0, &reg0) != HAL_OK ||
        drv_read(cs_port, cs_pin, 1, &reg1) != HAL_OK ||
        drv_read(cs_port, cs_pin, 2, &mode) != HAL_OK ||
        reg0 || reg1 || (mode & 0x60u))
        goto foc_finish;
    primask = __get_PRIMASK(); __disable_irq();
    fault_latched = 0;
    driver_diagnostic_active = 0;
    if (!spin_stop && !safety_fault_seen &&
        HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_SET)
    {
        tim->Instance->CCR1 = tim->Instance->CCR2 = tim->Instance->CCR3 = JOINT_PWM_PERIOD_TICKS / 2u;
        tim->Instance->EGR = TIM_EGR_UG;
        tim->Instance->CCER |= TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                               TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE;
        tim->Instance->BDTR |= TIM_BDTR_MOE;
        foc_result = 5;
    }
    __set_PRIMASK(primask);
    if (foc_result != 5u) goto foc_finish;
    /* Align at electrical angle 0 for 400ms to lock fresh zero offset */
    {
        float du, dv, dw;
        (void)math_svpwm(0.016f, 0.0f, &du, &dv, &dw);
        tim->Instance->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
        tim->Instance->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
    }
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < 400u)
    {
        uint32_t tick = HAL_GetTick();
        joint_safety_check_timeout(&safety_test[idx], tick);
        if (safety_test[idx].state != JOINT_SAFE_READY || safety_fault_seen || fault_latched ||
            HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_RESET)
        { foc_result = 3; goto foc_finish; }
        if (spin_stop) { foc_result = 4; goto foc_finish; }
    }
    {
        uint8_t retry;
        HAL_StatusTypeDef rc = HAL_ERROR;
        for (retry = 0; retry < 5u && rc != HAL_OK; ++retry)
            rc = read_encoder(espi, ecs_port, ecs_pin, &enc, &est);
        if (rc != HAL_OK)
            goto foc_finish;
    }
    foc_zero_e = foc_start_e = prev_enc = enc;
    foc_theta_e = 0.0f;
    foc_id_ref = 0.0f;
    foc_iq_ref = 0.0f;
    foc_pos_target = 0;
    joint_safety_encoder_refresh(&safety_test[idx]);
    foc_active = 1;
    start = last_vel_tick = HAL_GetTick();
    if (pos_mode == 3u) live_last_cmd_ms = start;
    while ((elapsed = (HAL_GetTick() - start)) < (pos_mode == 3u ? 30000u : FOC_DURATION_MS))
    {
        uint32_t tick = HAL_GetTick();
        joint_safety_check_timeout(&safety_test[idx], tick);
        if (safety_test[idx].state != JOINT_SAFE_READY || safety_fault_seen || fault_latched ||
            HAL_GPIO_ReadPin(flt_port, flt_pin) == GPIO_PIN_RESET)
        { foc_result = 3; goto foc_finish; }
        if (spin_stop) { foc_result = 4; goto foc_finish; }
        if (pos_mode == 3u && (tick - live_last_cmd_ms) > 15000u)
        { foc_result = 5; goto foc_finish; }
        if (read_encoder(espi, ecs_port, ecs_pin, &enc, &est) == HAL_OK)
        {
            int32_t step = (int32_t)enc - (int32_t)prev_enc;
            if (step > 8192) step -= 16384;
            if (step < -8192) step += 16384;
            unwrapped += step;
            prev_enc = enc;
            {
                int32_t d = (int32_t)enc - (int32_t)foc_zero_e;
                float th = edir * pp * ((float)d * two_pi / 16384.0f);
                while (th >= two_pi) th -= two_pi;
                while (th < 0.0f) th += two_pi;
                primask = __get_PRIMASK(); __disable_irq();
                foc_theta_e = th;
                joint_safety_encoder_refresh(&safety_test[idx]);
                __set_PRIMASK(primask);
            }
            foc_end_e = enc;
        }
        if ((tick - last_vel_tick) >= 10u)
        {
            float dt_s = (float)(tick - last_vel_tick) * 0.001f;
            float raw_rpm = ((float)(unwrapped - vel_prev_unwrapped) / 16384.0f) / dt_s * 60.0f;
            vel_prev_unwrapped = unwrapped;
            last_vel_tick = tick;
            foc_vel_rpm += 0.35f * (raw_rpm - foc_vel_rpm);
            if (pos_mode == 2u || (pos_mode == 3u && live_submode == 2u))
            {
                float target_rpm = (pos_mode == 2u)
                    ? ((elapsed < 1000u) ? 60.0f : (elapsed < 2500u ? 120.0f : -60.0f))
                    : math_limit(live_target, 250.0f, -250.0f);
                float verr = (edir * target_rpm) - foc_vel_rpm;
                vel_int = math_limit(vel_int + FOC_VEL_KI_A_PER_RPM_STEP * verr,
                                     FOC_IQ_VEL_LIMIT_A, -FOC_IQ_VEL_LIMIT_A);
                foc_iq_ref = math_limit(edir * (FOC_VEL_KP_A_PER_RPM * verr + vel_int),
                                        FOC_IQ_VEL_LIMIT_A, -FOC_IQ_VEL_LIMIT_A);
            }
        }
        if (pos_mode == 1u)
        {
            int32_t deg_counts = (elapsed < 800u) ? 0 : (elapsed < 1800u ? 4096 : (elapsed < 2800u ? 8192 : 0));
            foc_pos_target = (int32_t)(edir * (float)deg_counts);
            foc_pos_err = foc_pos_target - unwrapped;
            foc_iq_ref = math_limit(edir * FOC_POS_KP_A_PER_COUNT * (float)foc_pos_err,
                                    FOC_IQ_POS_LIMIT_A, -FOC_IQ_POS_LIMIT_A);
        }
        else if (pos_mode == 3u)
        {
            if (live_submode == 0u)
                foc_iq_ref = math_limit(live_target, FOC_IQ_VEL_LIMIT_A, -FOC_IQ_VEL_LIMIT_A);
            else if (live_submode == 1u)
            {
                foc_pos_target = (int32_t)(edir * (live_target * 16384.0f / 360.0f));
                foc_pos_err = foc_pos_target - unwrapped;
                foc_iq_ref = math_limit(edir * FOC_POS_KP_A_PER_COUNT * (float)foc_pos_err,
                                        FOC_IQ_POS_LIMIT_A, -FOC_IQ_POS_LIMIT_A);
            }
            if ((tick % 200u) == 0u)
            {
                static uint32_t last_tx;
                if (tick != last_tx)
                {
                    int ln;
                    last_tx = tick;
                    ln = snprintf(report_line, sizeof(report_line),
                                  "LIVE=M%u SM=%u TGT=%.1f RPM=%.1f E=%u ID=%.2f IQ=%.2f\r\n",
                                  (unsigned)(idx + 1u), live_submode, live_target,
                                  foc_vel_rpm, foc_end_e, foc_id_filt, foc_iq_filt);
                    if (ln > 0 && ln < (int)sizeof(report_line))
                        (void)CDC_Transmit_FS((uint8_t *)report_line, (uint16_t)ln);
                }
            }
        }
        else if (pos_mode == 0u)
        {
            foc_iq_ref = (elapsed < 600u) ? 0.0f : FOC_IQ_TARGET_A;
        }
        if (elapsed >= 1650u && foc_vel_snap[0] == 0.0f && foc_pos_err_snap[0] == 0 && foc_id_snap[0] == 0.0f)
        { foc_id_snap[0] = foc_id_filt; foc_iq_snap[0] = foc_iq_filt; foc_vq_snap[0] = foc_vq_out; foc_vel_snap[0] = foc_vel_rpm; foc_pos_err_snap[0] = foc_pos_err; }
        if (elapsed >= 2650u && foc_vel_snap[1] == 0.0f && foc_pos_err_snap[1] == 0 && foc_id_snap[1] == 0.0f)
        { foc_id_snap[1] = foc_id_filt; foc_iq_snap[1] = foc_iq_filt; foc_vq_snap[1] = foc_vq_out; foc_vel_snap[1] = foc_vel_rpm; foc_pos_err_snap[1] = foc_pos_err; }
        if (elapsed >= 3800u && foc_vel_snap[2] == 0.0f && foc_pos_err_snap[2] == 0 && foc_id_snap[2] == 0.0f)
        { foc_id_snap[2] = foc_id_filt; foc_iq_snap[2] = foc_iq_filt; foc_vq_snap[2] = foc_vq_out; foc_vel_snap[2] = foc_vel_rpm; foc_pos_err_snap[2] = foc_pos_err; }
    }
foc_finish:
    foc_active = 0;
    stop_outputs();
    driver_diagnostic_active = 0;
    safety_test_active = 0;
    tim->Instance->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                             TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
    (void)HAL_TIM_Base_Stop(&htim1);
    (void)HAL_TIM_Base_Stop(&htim8);
    (void)HAL_ADCEx_InjectedStop_IT(adc_m);
    (void)HAL_ADCEx_InjectedStop(adc_s);
    if (spin_stop) foc_result = 4;
    else if (safety_fault_seen || fault_latched) foc_result = 3;
    joint_safety_disarm(&safety_test[idx]);
    spin_active = 0;
    request = 0;
}

static void dual_live_once(uint8_t calibrate)
{
    uint16_t reg0, reg1, mode, enc = 0, prev_e[2] = {0, 0};
    uint16_t stored_zero[2];
    uint32_t stored_sequence;
    uint8_t zero_ready = 0;
    int32_t unwrapped[2] = {0, 0}, vel_prev[2] = {0, 0};
    float vel_int[2] = {0.0f, 0.0f};
    float vel_cmd_rpm[2] = {0.0f, 0.0f};
    uint8_t est = 0, i;
    uint32_t start, last_vel_tick, last_tx = 0, primask;
    const float two_pi = 6.2831853f;
    SPI_HandleTypeDef *espi[2] = {&hspi1, &hspi3};
    GPIO_TypeDef *ecs_p[2] = {ENC1_CS_GPIO_Port, ENC2_CS_GPIO_Port};
    uint16_t ecs_pin[2] = {ENC1_CS_Pin, ENC2_CS_Pin};
    GPIO_TypeDef *cs_p[2] = {M1_DRV_CS_GPIO_Port, M2_DRV_CS_GPIO_Port};
    uint16_t cs_pin[2] = {M1_DRV_CS_Pin, M2_DRV_CS_Pin};
    GPIO_TypeDef *flt_p[2] = {M1_DRV_NFAULT_GPIO_Port, M2_DRV_NFAULT_GPIO_Port};
    uint16_t flt_pin[2] = {M1_DRV_NFAULT_Pin, M2_DRV_NFAULT_Pin};
    const float pp[2] = {FOC_M1_POLE_PAIRS, FOC_M2_POLE_PAIRS};
    const float edir[2] = {FOC_M1_ENC_DIR, FOC_M2_ENC_DIR};
    dual_result = 2;
    dual_err = 0;
    dual_end_pending = 0;
    joint_origin_motor_deg[0] = joint_origin_motor_deg[1] = 0.0f;
    joint_zero_pending = joint_limit_armed = 0;
    dual_hold_mask = 0;
    dual_active = 0;
    dual_output_speed_mode[0] = dual_output_speed_mode[1] = 0;
    foc_axis_on[0] = foc_axis_on[1] = 0;
    for (i = 0; i < 2u; ++i)
    {
        d_id_ref[i] = d_iq_ref[i] = d_int_d[i] = d_int_q[i] = 0.0f;
        d_id_filt[i] = d_iq_filt[i] = d_vd_out[i] = d_vq_out[i] = 0.0f;
        d_id_lpf[i] = d_iq_lpf[i] = 0.0f;
        d_omega_e[i] = 0.0f;
        d_vel_rpm[i] = 0.0f;
        d_isr_cycles[i] = 0;
        d_zero_e[i] = d_end_e[i] = 0;
    }
    stop_outputs();
    if (calibrate) cal_ram_valid = 0;
    if (FOC_M1_POLE_PAIRS != 7.0f || FOC_M2_POLE_PAIRS != 7.0f ||
        FOC_M1_ENC_DIR != 1.0f || FOC_M2_ENC_DIR != -1.0f ||
        (!calibrate && !joint_cal_load(stored_zero, &stored_sequence)))
    { dual_result = 2; dual_err = 16; dual_end_pending = 1; foc_mode = 0; return; }
    if (!power_stage_validated) { dual_result = 1; dual_err = 1; dual_end_pending = 1; foc_mode = 0; return; }
    if (adc_diag_result) { dual_err = 2; dual_end_pending = 1; foc_mode = 0; return; }
    fault_latched = 0; /* clear stale latch; live DRV + nFAULT + ADC checks still run below */
    spin_active = 1;
    read_injected_diagnostics();
    if (injected_result != 3u || spin_stop) { dual_err = 3; goto dual_finish; }
    for (i = 0; i < 2u; ++i)
    {
        if (injected_values[i * 2u] < 1900u || injected_values[i * 2u] > 2200u ||
            injected_values[i * 2u + 1u] < 1900u || injected_values[i * 2u + 1u] > 2200u)
        { dual_err = 4; goto dual_finish; }
        joint_safety_init(&safety_test[i]);
        if (!joint_safety_arm(&safety_test[i], injected_values[i * 2u],
                              injected_values[i * 2u + 1u],
                              JOINT_TRIAL_CURRENT_COUNTS, 2u, HAL_GetTick()))
        { dual_err = 5; goto dual_finish; }
    }
    safety_test_inject = 0;
    safety_irq_count[0] = safety_irq_count[1] = 0;
    safety_fault_seen = 0;
    safety_test_active = 1;
    if (HAL_ADCEx_InjectedStart(&hadc2) != HAL_OK || HAL_ADCEx_InjectedStart_IT(&hadc1) != HAL_OK ||
        HAL_ADCEx_InjectedStart(&hadc4) != HAL_OK || HAL_ADCEx_InjectedStart_IT(&hadc3) != HAL_OK ||
        HAL_TIM_Base_Start(&htim8) != HAL_OK || HAL_TIM_Base_Start(&htim1) != HAL_OK)
    { dual_err = 6; goto dual_finish; }
    start = HAL_GetTick();
    while ((safety_irq_count[0] < 128u || safety_irq_count[1] < 128u) && !safety_fault_seen && !spin_stop)
        if ((HAL_GetTick() - start) > 20u) { dual_err = 7; goto dual_finish; }
    if (safety_fault_seen || spin_stop) { dual_err = 7; goto dual_finish; }
    driver_diagnostic_active = 1;
    HAL_GPIO_WritePin(M1_DRV_EN_GPIO_Port, M1_DRV_EN_Pin, GPIO_PIN_SET);
    HAL_GPIO_WritePin(M2_DRV_EN_GPIO_Port, M2_DRV_EN_Pin, GPIO_PIN_SET);
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < JOINT_DRIVER_WAKE_MS)
        if (spin_stop || safety_fault_seen) { dual_err = 8; goto dual_finish; }
    for (i = 0; i < 2u; ++i)
    {
        if (drv_read(cs_p[i], cs_pin[i], 0, &reg0) != HAL_OK ||
            drv_read(cs_p[i], cs_pin[i], 1, &reg1) != HAL_OK ||
            drv_read(cs_p[i], cs_pin[i], 2, &mode) != HAL_OK ||
            reg0 || reg1 || (mode & 0x60u))
        { dual_err = (uint8_t)(8u + i); goto dual_finish; }
    }
    primask = __get_PRIMASK(); __disable_irq();
    fault_latched = 0;
    driver_diagnostic_active = 0;
    if (!spin_stop && !safety_fault_seen &&
        HAL_GPIO_ReadPin(flt_p[0], flt_pin[0]) == GPIO_PIN_SET &&
        HAL_GPIO_ReadPin(flt_p[1], flt_pin[1]) == GPIO_PIN_SET)
    {
        TIM1->CCR1 = TIM1->CCR2 = TIM1->CCR3 = JOINT_PWM_PERIOD_TICKS / 2u;
        TIM8->CCR1 = TIM8->CCR2 = TIM8->CCR3 = JOINT_PWM_PERIOD_TICKS / 2u;
        TIM1->EGR = TIM_EGR_UG;
        TIM8->EGR = TIM_EGR_UG;
        TIM1->CCER |= TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                      TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE;
        TIM8->CCER |= TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                      TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE;
        TIM1->BDTR |= TIM_BDTR_MOE;
        TIM8->BDTR |= TIM_BDTR_MOE;
        dual_result = 5;
    }
    __set_PRIMASK(primask);
    if (dual_result != 5u) { dual_err = 10; goto dual_finish; }
    if (calibrate)
    {
    /* Soft-ramp alignment at electrical angle 0 (0 -> 0.016f over 150ms, hold 250ms) */
    start = HAL_GetTick();
    {
        uint32_t last_align_tick = start - 1u;
        while ((HAL_GetTick() - start) < 400u)
        {
            uint32_t tick = HAL_GetTick();
            if (tick != last_align_tick)
            {
                uint32_t el = tick - start;
                float amod = (el < 150u) ? (0.016f * (float)el / 150.0f) : 0.016f;
                float du, dv, dw;
                last_align_tick = tick;
                (void)math_svpwm(amod, 0.0f, &du, &dv, &dw);
                TIM1->CCR1 = TIM8->CCR1 = (uint32_t)(du * JOINT_PWM_PERIOD_TICKS);
                TIM1->CCR2 = TIM8->CCR2 = (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS);
                TIM1->CCR3 = TIM8->CCR3 = (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS);
            }
            joint_safety_check_timeout(&safety_test[0], HAL_GetTick());
            joint_safety_check_timeout(&safety_test[1], HAL_GetTick());
            if (safety_test[0].state != JOINT_SAFE_READY || safety_test[1].state != JOINT_SAFE_READY ||
                safety_fault_seen || fault_latched ||
                HAL_GPIO_ReadPin(flt_p[0], flt_pin[0]) == GPIO_PIN_RESET ||
                HAL_GPIO_ReadPin(flt_p[1], flt_pin[1]) == GPIO_PIN_RESET)
            { dual_result = 3; dual_err = 12; goto dual_finish; }
            if (spin_stop) { dual_result = 4; goto dual_finish; }
        }
    }
    } /* Explicit calibration only; normal DUAL never aligns. */
    for (i = 0; i < 2u; ++i)
    {
        uint8_t retry;
        HAL_StatusTypeDef rc = HAL_ERROR;
        for (retry = 0; retry < 5u && rc != HAL_OK; ++retry)
            rc = read_encoder(espi[i], ecs_p[i], ecs_pin[i], &enc, &est);
        if (rc != HAL_OK)
        { dual_result = 2; dual_err = (uint8_t)(11u + i); goto dual_finish; }
        float initial_theta;
        d_zero_e[i] = calibrate ? enc : stored_zero[i];
        d_end_e[i] = prev_e[i] = enc;
        initial_theta = edir[i] * pp[i] * ((float)((int32_t)enc - d_zero_e[i]) * two_pi / 16384.0f);
        while (initial_theta >= two_pi) initial_theta -= two_pi;
        while (initial_theta < 0.0f) initial_theta += two_pi;
        d_theta_e[i] = initial_theta;
    }
    zero_ready = 1;
    joint_safety_encoder_refresh(&safety_test[0]);
    joint_safety_encoder_refresh(&safety_test[1]);
    foc_axis_on[0] = foc_axis_on[1] = 1;
    dual_active = 1;
    start = last_vel_tick = live_last_cmd_ms = HAL_GetTick();
    while ((HAL_GetTick() - start) < 300000u)
    {
        uint32_t tick = HAL_GetTick();
        float deg[2], rpm[2];
        joint_safety_check_timeout(&safety_test[0], tick);
        joint_safety_check_timeout(&safety_test[1], tick);
        if (safety_test[0].state != JOINT_SAFE_READY || safety_test[1].state != JOINT_SAFE_READY ||
            safety_fault_seen || fault_latched ||
            HAL_GPIO_ReadPin(flt_p[0], flt_pin[0]) == GPIO_PIN_RESET ||
            HAL_GPIO_ReadPin(flt_p[1], flt_pin[1]) == GPIO_PIN_RESET)
        { dual_result = 3; dual_err = 13; goto dual_finish; }
        if (spin_stop) { dual_result = 4; goto dual_finish; }
        if (dual_algo == 0u &&
            ((dual_output_speed_mode[0] && dual_submode[0] == 2u) ||
             (dual_output_speed_mode[1] && dual_submode[1] == 2u)) &&
            (int32_t)(tick - live_last_cmd_ms) > (int32_t)JOINT_OUTPUT_LINK_TIMEOUT_MS)
        { dual_result = 3; dual_err = 14; goto dual_finish; }
        if ((tick - live_last_cmd_ms) > 60000u) { dual_result = 5; goto dual_finish; }
        for (i = 0; i < 2u; ++i)
        {
            if (read_encoder(espi[i], ecs_p[i], ecs_pin[i], &enc, &est) == HAL_OK)
            {
                int32_t step = (int32_t)enc - (int32_t)prev_e[i];
                if (step > 8192) step -= 16384;
                if (step < -8192) step += 16384;
                unwrapped[i] += step;
                prev_e[i] = enc;
                {
                    int32_t d = (int32_t)enc - (int32_t)d_zero_e[i];
                    float th = edir[i] * pp[i] * ((float)d * two_pi / 16384.0f);
                    while (th >= two_pi) th -= two_pi;
                    while (th < 0.0f) th += two_pi;
                    primask = __get_PRIMASK(); __disable_irq();
                    d_theta_e[i] = th;
                    joint_safety_encoder_refresh(&safety_test[i]);
                    __set_PRIMASK(primask);
                }
                d_end_e[i] = enc;
            }
            /* Unified mechanical coordinates: +d_iq_ref ALWAYS drives +deg and +rpm on BOTH axes */
            deg[i] = edir[i] * ((float)unwrapped[i] * 360.0f / 16384.0f);
        }
        if (joint_zero_pending)
        {
            uint8_t pending;
            primask = __get_PRIMASK(); __disable_irq();
            pending = joint_zero_pending;
            joint_zero_pending = 0;
            for (i = 0; i < 2u; ++i)
            {
                if (!(pending & (uint8_t)(1u << i))) continue;
                if (dual_algo == 0u && dual_submode[i] == 1u &&
                    d_vel_rpm[i] < 2.0f && d_vel_rpm[i] > -2.0f)
                {
                    joint_origin_motor_deg[i] = deg[i];
                    dual_target[i] = deg[i];
                    joint_limit_armed |= (uint8_t)(1u << i);
                }
                else if (joint_cmd_rejected < 0xffffffffu) ++joint_cmd_rejected;
            }
            __set_PRIMASK(primask);
        }
        for (i = 0; i < 2u; ++i)
        {
            float displacement = (deg[i] - joint_origin_motor_deg[i]) / JOINT_GEAR_RATIO;
            if ((joint_limit_armed & (uint8_t)(1u << i)) &&
                (displacement > JOINT_OUTPUT_TRAVEL_LIMIT_DEG ||
                 displacement < -JOINT_OUTPUT_TRAVEL_LIMIT_DEG))
            { dual_result = 3; dual_err = 15; goto dual_finish; }
        }
        if ((tick - last_vel_tick) >= 10u)
        {
            float dt_s = (float)(tick - last_vel_tick) * 0.001f;
            last_vel_tick = tick;
            for (i = 0; i < 2u; ++i)
            {
                float raw_rpm = edir[i] * (((float)(unwrapped[i] - vel_prev[i]) / 16384.0f) / dt_s * 60.0f);
                vel_prev[i] = unwrapped[i];
                d_vel_rpm[i] += 0.20f * (raw_rpm - d_vel_rpm[i]);
                d_omega_e[i] = d_vel_rpm[i] * (6.2831853f / 60.0f) * pp[i];
                if (dual_algo == 0u && dual_submode[i] == 2u)
                {
                    float trpm = math_limit(dual_target[i], 1200.0f, -1200.0f);
                    float step_r = dual_output_speed_mode[i]
                        ? joint_output_ramp_delta(trpm - vel_cmd_rpm[i], dt_s)
                        : math_limit(trpm - vel_cmd_rpm[i], 8.0f, -8.0f);
                    float verr;
                    vel_cmd_rpm[i] += step_r;
                    verr = vel_cmd_rpm[i] - d_vel_rpm[i];
                    vel_int[i] = math_limit(vel_int[i] + FOC_VEL_KI_A_PER_RPM_STEP * verr, 0.80f, -0.80f);
                    d_iq_ref[i] = math_limit(FOC_VEL_KP_A_PER_RPM * verr + vel_int[i], 0.80f, -0.80f);
                }
                else
                {
                    vel_int[i] = 0.0f;
                    vel_cmd_rpm[i] = d_vel_rpm[i];
                }
            }
        }
        rpm[0] = d_vel_rpm[0];
        rpm[1] = d_vel_rpm[1];
        if (dual_hold_mask)
        {
            uint8_t hm;
            primask = __get_PRIMASK(); __disable_irq();
            hm = dual_hold_mask;
            dual_hold_mask = 0;
            __set_PRIMASK(primask);
            for (i = 0; i < 2u; ++i)
            {
                if (hm & (uint8_t)(1u << i))
                {
                    dual_submode[i] = 1u;
                    dual_target[i] = deg[i];
                    vel_int[i] = 0.0f;
                }
            }
        }
        if (dual_algo == 1u)
        {
            /* SYNC: M1 gentle damping, M2 tracks M1 angle */
            d_iq_ref[0] = math_limit(-0.0010f * rpm[0], 0.15f, -0.15f);
            d_iq_ref[1] = math_limit(0.018f * (deg[0] - deg[1]) - 0.0012f * rpm[1], 0.45f, -0.45f);
        }
        else if (dual_algo == 2u)
        {
            /* HAPTIC: bilateral mirror force feedback (move either, feel the other) */
            float diff = deg[1] - deg[0];
            d_iq_ref[0] = math_limit(0.014f * diff - 0.0010f * rpm[0], 0.40f, -0.40f);
            d_iq_ref[1] = math_limit(-0.014f * diff - 0.0010f * rpm[1], 0.40f, -0.40f);
        }
        else if (dual_algo == 3u)
        {
            /* SPRING: virtual spring-damper centered at 0 deg on both axes */
            for (i = 0; i < 2u; ++i)
                d_iq_ref[i] = math_limit(-0.012f * deg[i] - 0.0012f * rpm[i], 0.45f, -0.45f);
        }
        else if (dual_algo == 4u)
        {
            /* DETENT: virtual 12-step magnetic knob (30 deg per click) */
            for (i = 0; i < 2u; ++i)
            {
                float slot = (float)((int32_t)((deg[i] + (deg[i] >= 0.0f ? 15.0f : -15.0f)) / 30.0f)) * 30.0f;
                d_iq_ref[i] = math_limit(0.025f * (slot - deg[i]) - 0.0012f * rpm[i], 0.45f, -0.45f);
            }
        }
        else if (dual_algo == 5u)
        {
            /* WAVE: smooth dual-axis anti-phase +/-90 deg sine wave (0.5 Hz) */
            float s_w, c_w;
            float ph = 6.2831853f * 0.5f * ((float)(tick - start) * 0.001f);
            math_sin_cos(ph, &s_w, &c_w);
            (void)c_w;
            for (i = 0; i < 2u; ++i)
            {
                float tgt_deg = (i == 0u ? 90.0f : -90.0f) * s_w;
                d_iq_ref[i] = math_limit(0.018f * (tgt_deg - deg[i]) - 0.0012f * rpm[i], 0.40f, -0.40f);
            }
        }
        else
        {
            for (i = 0; i < 2u; ++i)
            {
                if (dual_submode[i] == 0u)
                    d_iq_ref[i] = math_limit(dual_target[i], 0.80f, -0.80f);
                else if (dual_submode[i] == 1u)
                    d_iq_ref[i] = math_limit(0.018f * (dual_target[i] - deg[i]) - 0.0012f * rpm[i], 0.45f, -0.45f);
            }
        }
        if ((tick - last_tx) >= 250u)
        {
            int ln;
            int32_t d0 = (int32_t)(deg[0] * 10.0f), d1 = (int32_t)(deg[1] * 10.0f);
            int32_t r0 = (int32_t)(rpm[0] * 10.0f), r1 = (int32_t)(rpm[1] * 10.0f);
            int32_t q0 = (int32_t)(d_iq_filt[0] * 100.0f), q1 = (int32_t)(d_iq_filt[1] * 100.0f);
            int32_t jd0 = (int32_t)((deg[0] - joint_origin_motor_deg[0]) * 10.0f / JOINT_GEAR_RATIO);
            int32_t jd1 = (int32_t)((deg[1] - joint_origin_motor_deg[1]) * 10.0f / JOINT_GEAR_RATIO);
            int32_t jr0 = (int32_t)((float)r0 / JOINT_GEAR_RATIO), jr1 = (int32_t)((float)r1 / JOINT_GEAR_RATIO);
            last_tx = tick;
            HAL_GPIO_TogglePin(LED_STATUS_GPIO_Port, LED_STATUS_Pin);
            ln = snprintf(report_line, sizeof(report_line),
                          "DUAL A=%u DEG=%s%ld.%ld,%s%ld.%ld RPM=%s%ld.%ld,%s%ld.%ld IQ=%s%ld.%02ld,%s%ld.%02ld JDEG=%s%ld.%ld,%s%ld.%ld JRPM=%s%ld.%ld,%s%ld.%ld JERR=%lu JARM=%u\r\n",
                          dual_algo,
                          d0 < 0 ? "-" : "", (long)((d0 < 0 ? -d0 : d0) / 10), (long)((d0 < 0 ? -d0 : d0) % 10),
                          d1 < 0 ? "-" : "", (long)((d1 < 0 ? -d1 : d1) / 10), (long)((d1 < 0 ? -d1 : d1) % 10),
                          r0 < 0 ? "-" : "", (long)((r0 < 0 ? -r0 : r0) / 10), (long)((r0 < 0 ? -r0 : r0) % 10),
                          r1 < 0 ? "-" : "", (long)((r1 < 0 ? -r1 : r1) / 10), (long)((r1 < 0 ? -r1 : r1) % 10),
                          q0 < 0 ? "-" : "", (long)((q0 < 0 ? -q0 : q0) / 100), (long)((q0 < 0 ? -q0 : q0) % 100),
                          q1 < 0 ? "-" : "", (long)((q1 < 0 ? -q1 : q1) / 100), (long)((q1 < 0 ? -q1 : q1) % 100),
                          jd0 < 0 ? "-" : "", (long)((jd0 < 0 ? -jd0 : jd0) / 10), (long)((jd0 < 0 ? -jd0 : jd0) % 10),
                          jd1 < 0 ? "-" : "", (long)((jd1 < 0 ? -jd1 : jd1) / 10), (long)((jd1 < 0 ? -jd1 : jd1) % 10),
                          jr0 < 0 ? "-" : "", (long)((jr0 < 0 ? -jr0 : jr0) / 10), (long)((jr0 < 0 ? -jr0 : jr0) % 10),
                          jr1 < 0 ? "-" : "", (long)((jr1 < 0 ? -jr1 : jr1) / 10), (long)((jr1 < 0 ? -jr1 : jr1) % 10),
                          (unsigned long)joint_cmd_rejected, joint_limit_armed);
            if (ln > 0 && ln < (int)sizeof(report_line))
                (void)CDC_Transmit_FS((uint8_t *)report_line, (uint16_t)ln);
        }
    }
dual_finish:
    dual_active = 0;
    dual_output_speed_mode[0] = dual_output_speed_mode[1] = 0;
    foc_axis_on[0] = foc_axis_on[1] = 0;
    stop_outputs();
    driver_diagnostic_active = 0;
    safety_test_active = 0;
    TIM1->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                    TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
    TIM8->CCER &= ~(TIM_CCER_CC1E | TIM_CCER_CC1NE | TIM_CCER_CC2E |
                    TIM_CCER_CC2NE | TIM_CCER_CC3E | TIM_CCER_CC3NE);
    (void)HAL_TIM_Base_Stop(&htim1);
    (void)HAL_TIM_Base_Stop(&htim8);
    (void)HAL_ADCEx_InjectedStop_IT(&hadc1);
    (void)HAL_ADCEx_InjectedStop_IT(&hadc3);
    (void)HAL_ADCEx_InjectedStop(&hadc2);
    (void)HAL_ADCEx_InjectedStop(&hadc4);
    if (spin_stop) dual_result = 4;
    else if (safety_fault_seen || fault_latched) dual_result = 3;
    if (calibrate && zero_ready && !safety_fault_seen && !fault_latched &&
        dual_err == 0u && (dual_result == 4u || dual_result == 5u))
    {
        cal_ram_zero[0] = d_zero_e[0]; cal_ram_zero[1] = d_zero_e[1];
        cal_ram_valid = 1;
    }
    joint_safety_disarm(&safety_test[0]);
    joint_safety_disarm(&safety_test[1]);
    dual_end_pending = 1;
    foc_mode = 0; /* resume idle encoder heartbeat after one-shot DUAL_END */
    spin_active = 0;
    request = 0;
}

void JointBringup_Init(void)
{
    request = 0;
    fault_latched = 0;
    stop_outputs();
    /* Diagnostic timing experiment: clock idle low, sample on falling edge. */
    hspi1.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi1.Init.CLKPhase = SPI_PHASE_2EDGE;
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
    hspi3.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi3.Init.CLKPhase = SPI_PHASE_2EDGE;
    hspi3.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_64;
    if (HAL_SPI_Init(&hspi1) != HAL_OK || HAL_SPI_Init(&hspi3) != HAL_OK)
        Error_Handler();
    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
}

static float parse_signed_float(const uint8_t *s, uint32_t len)
{
    uint32_t i = 0;
    float sign = 1.0f, val = 0.0f, frac = 0.1f;
    uint8_t seen_dot = 0;
    if (i < len && s[i] == '-') { sign = -1.0f; ++i; }
    else if (i < len && s[i] == '+') { ++i; }
    for (; i < len; ++i)
    {
        if (s[i] == '.') { seen_dot = 1; continue; }
        if (s[i] < '0' || s[i] > '9') break;
        if (!seen_dot) val = val * 10.0f + (float)(s[i] - '0');
        else { val += (float)(s[i] - '0') * frac; frac *= 0.1f; }
    }
    return sign * val;
}

static void dispatch_usb_cmd(const uint8_t *data, uint32_t length)
{
    if (length >= 4u && data[0] == 'S' && data[1] == 'T' && data[2] == 'O' && data[3] == 'P')
    {
        spin_stop = 1;
        stop_outputs();
        request = 3u;
    }
    else if (foc_active && foc_pos_mode == 3u && length >= 3u && data[1] == '=' &&
             (data[0] == 'T' || data[0] == 'P' || data[0] == 'V'))
    {
        live_submode = (uint8_t)(data[0] == 'T' ? 0u : (data[0] == 'P' ? 1u : 2u));
        live_target = parse_signed_float(data + 2u, length - 2u);
        live_last_cmd_ms = HAL_GetTick();
    }
    else if (dual_active && length >= 4u && data[0] == 'F' && data[1] == 'R' && data[2] == 'E' && data[3] == 'E')
    {
        dual_algo = 0u;
        dual_hold_mask = 3u;
        live_last_cmd_ms = HAL_GetTick();
    }
    else if (length >= 4u && data[0] == 'S' && data[1] == 'Y' && data[2] == 'N' && data[3] == 'C')
    {
        dual_algo = 1u;
        live_last_cmd_ms = HAL_GetTick();
        if (!dual_active && !spin_active) { spin_stop = 0; foc_mode = 2; cal_mode = 0; request = 19u; }
    }
    else if (length >= 6u && data[0] == 'H' && data[1] == 'A' && data[2] == 'P' && data[3] == 'T' && data[4] == 'I' && data[5] == 'C')
    {
        dual_algo = 2u;
        live_last_cmd_ms = HAL_GetTick();
        if (!dual_active && !spin_active) { spin_stop = 0; foc_mode = 2; cal_mode = 0; request = 19u; }
    }
    else if (length >= 6u && data[0] == 'S' && data[1] == 'P' && data[2] == 'R' && data[3] == 'I' && data[4] == 'N' && data[5] == 'G')
    {
        dual_algo = 3u;
        live_last_cmd_ms = HAL_GetTick();
        if (!dual_active && !spin_active) { spin_stop = 0; foc_mode = 2; cal_mode = 0; request = 19u; }
    }
    else if (length >= 6u && data[0] == 'D' && data[1] == 'E' && data[2] == 'T' && data[3] == 'E' && data[4] == 'N' && data[5] == 'T')
    {
        dual_algo = 4u;
        live_last_cmd_ms = HAL_GetTick();
        if (!dual_active && !spin_active) { spin_stop = 0; foc_mode = 2; cal_mode = 0; request = 19u; }
    }
    else if (length >= 4u && data[0] == 'W' && data[1] == 'A' && data[2] == 'V' && data[3] == 'E')
    {
        dual_algo = 5u;
        live_last_cmd_ms = HAL_GetTick();
        if (!dual_active && !spin_active) { spin_stop = 0; foc_mode = 2; cal_mode = 0; request = 19u; }
    }
    else if (length == 3u && data[0] == 'J' && data[1] == 'Z' &&
             (data[2] == '1' || data[2] == '2'))
    {
        if (dual_active)
        {
            joint_zero_pending |= (uint8_t)(1u << (data[2] - '1'));
            live_last_cmd_ms = HAL_GetTick();
        }
        else if (joint_cmd_rejected < 0xffffffffu) ++joint_cmd_rejected;
    }
    else if (length == 2u && data[0] == 'J' && data[1] == 'H')
    {
        if (dual_active)
            live_last_cmd_ms = HAL_GetTick();
    }
    else if (length > 0u && data[0] == 'J')
    {
        uint8_t ax, mode;
        float target;
        if (dual_active && joint_output_decode(data, length, &ax, &mode, &target))
        {
            if (dual_algo != 0u)
                dual_hold_mask |= (uint8_t)(1u << (1u - ax));
            dual_algo = 0u;
            dual_submode[ax] = mode;
            dual_output_speed_mode[ax] = (uint8_t)(mode == 2u);
            dual_target[ax] = target + (mode == 1u ? joint_origin_motor_deg[ax] : 0.0f);
            live_last_cmd_ms = HAL_GetTick();
        }
        else if (joint_cmd_rejected < 0xffffffffu)
            ++joint_cmd_rejected;
    }
    else if (dual_active && length >= 4u && data[2] == '=' &&
             (data[0] == 'T' || data[0] == 'P' || data[0] == 'V') &&
             (data[1] == '1' || data[1] == '2'))
    {
        uint8_t ax = (uint8_t)(data[1] - '1');
        if (dual_algo != 0u)
            dual_hold_mask |= (uint8_t)(1u << (1u - ax));
        dual_algo = 0u;
        dual_submode[ax] = (uint8_t)(data[0] == 'T' ? 0u : (data[0] == 'P' ? 1u : 2u));
        dual_output_speed_mode[ax] = 0;
        dual_target[ax] = parse_signed_float(data + 3u, length - 3u);
        live_last_cmd_ms = HAL_GetTick();
    }
    else if (spin_active || request == 3u)
        return;
    else if (length == 7u && memcmp(data, "CALDUAL", 7u) == 0)
    {
        spin_stop = 0; foc_mode = 2; cal_mode = 0; dual_algo = 0;
        dual_submode[0] = dual_submode[1] = 1;
        dual_target[0] = dual_target[1] = 0.0f;
        request = 22u;
    }
    else if (length == 5u && memcmp(data, "CINFO", 5u) == 0) request = 23u;
    else if (length == 5u && memcmp(data, "CSAVE", 5u) == 0) request = 24u;
    else if (length >= 4u && data[0] == 'D' && data[1] == 'U' && data[2] == 'A' && data[3] == 'L')
    {
        spin_stop = 0;
        foc_mode = 2;
        cal_mode = 0;
        dual_algo = 0u;
        dual_submode[0] = dual_submode[1] = 1u;
        dual_target[0] = dual_target[1] = 0.0f;
        request = 19u;
    }
    else if (!JOINT_ALLOW_LEGACY_ALIGNMENT &&
             ((length >= 2u && data[0] == 'G' && data[1] == 'O') ||
              (length >= 3u && memcmp(data, "CAL", 3u) == 0) ||
              (length >= 3u && memcmp(data, "FOC", 3u) == 0) ||
              (length >= 3u && memcmp(data, "POS", 3u) == 0) ||
              (length >= 3u && memcmp(data, "VEL", 3u) == 0) ||
              (length >= 4u && memcmp(data, "LIVE", 4u) == 0) ||
              (length >= 2u && data[0] == 'P' && (data[1] == 'U' || data[1] == 'V' || data[1] == 'W'))))
        ++joint_cmd_rejected;
    else if (length >= 5u && data[0] == 'L' && data[1] == 'I' && data[2] == 'V' &&
             data[3] == 'E' && (data[4] == '1' || data[4] == '2'))
    {
        spin_stop = 0;
        foc_mode = 1;
        cal_mode = 0;
        live_submode = 1u;
        live_target = 0.0f;
        request = (uint8_t)(data[4] == '1' ? 18u : 17u);
    }
    else if (length >= 3u && data[0] == 'G' && data[1] == 'O' && (data[2] == '1' || data[2] == '2'))
    {
        spin_stop = 0;
        spin_phase_sel = 0;
        request = (uint8_t)(data[2] - '0');
    }
    else if (length >= 3u && data[0] == 'P' && (data[1] == 'U' || data[1] == 'V' || data[1] == 'W') &&
             (data[2] == '1' || data[2] == '2'))
    {
        spin_stop = 0;
        spin_phase_sel = (uint8_t)(data[1] == 'U' ? 1u : (data[1] == 'V' ? 2u : 3u));
        request = (uint8_t)(data[2] - '0');
    }
    else if (length >= 4u && data[0] == 'C' && data[1] == 'A' && data[2] == 'L' &&
             (data[3] == '1' || data[3] == '2'))
    {
        spin_stop = 0;
        cal_mode = 1;
        request = (uint8_t)(data[3] == '1' ? 9u : 10u);
    }
    else if (length >= 4u && data[0] == 'F' && data[1] == 'O' && data[2] == 'C' &&
             (data[3] == '1' || data[3] == '2'))
    {
        spin_stop = 0;
        foc_mode = 1;
        cal_mode = 0;
        request = (uint8_t)(data[3] == '1' ? 12u : 11u);
    }
    else if (length >= 4u && data[0] == 'P' && data[1] == 'O' && data[2] == 'S' &&
             (data[3] == '1' || data[3] == '2'))
    {
        spin_stop = 0;
        foc_mode = 1;
        cal_mode = 0;
        request = (uint8_t)(data[3] == '1' ? 14u : 13u);
    }
    else if (length >= 4u && data[0] == 'V' && data[1] == 'E' && data[2] == 'L' &&
             (data[3] == '1' || data[3] == '2'))
    {
        spin_stop = 0;
        foc_mode = 1;
        cal_mode = 0;
        request = (uint8_t)(data[3] == '1' ? 16u : 15u);
    }
    else if (length >= 3u && data[0] == 'D' && data[1] == 'R' && data[2] == 'V')
        request = 4u;
    else if (length >= 3u && data[0] == 'A' && data[1] == 'D' && data[2] == 'C')
        request = 5u;
    else if (length >= 3u && data[0] == 'I' && data[1] == 'N' && data[2] == 'J')
        request = 6u;
    else if (length >= 3u && data[0] == 'S' && data[1] == 'F' && data[2] == 'T')
        request = 7u;
    else if (length >= 3u && data[0] == 'S' && data[1] == 'F' && data[2] == '2')
        request = 8u;
}

void JointBringup_OnUsbPacket(const uint8_t *data, uint32_t length)
{
    uint32_t i;
    uint8_t saw_eol = 0;
    for (i = 0; i < length; ++i)
    {
        uint8_t c = data[i];
        if (c >= 'a' && c <= 'z') c = (uint8_t)(c - 'a' + 'A');
        if (c == '\r' || c == '\n' || c == ';')
        {
            saw_eol = 1;
            if (usb_rx_len > 0u)
            {
                dispatch_usb_cmd((const uint8_t *)usb_rx_line, usb_rx_len);
                usb_rx_len = 0;
            }
            continue;
        }
        if (c == ' ' && usb_rx_len == 0u) continue;
        if (usb_rx_len < (uint8_t)(sizeof(usb_rx_line) - 1u))
            usb_rx_line[usb_rx_len++] = (char)c;
    }
    /* Also accept raw packets without CR/LF (e.g. XCOM without newline or Python scripts) */
    if (!saw_eol && usb_rx_len > 0u)
    {
        dispatch_usb_cmd((const uint8_t *)usb_rx_line, usb_rx_len);
        usb_rx_len = 0;
    }
}

void JointBringup_OnFault(uint16_t pin)
{
    if (pin == M1_DRV_NFAULT_Pin || pin == M2_DRV_NFAULT_Pin)
    {
        fault_latched = 1u;
        if (!driver_diagnostic_active)
            stop_outputs();
    }
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *adc)
{
    uint8_t idx = (adc != NULL && (adc->Instance == ADC3 || adc->Instance == ADC4)) ? 1u : 0u;
    if (safety_test_active)
    {
        joint_safety_adc_fault(&safety_test[idx]);
        safety_fault_seen = 1;
        stop_outputs();
    }
}

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
    JointBringup_OnFault(pin);
}

void JointBringup_Poll(void)
{
    static uint32_t last_report;
    uint16_t a1 = 0, a2 = 0;
    uint8_t s1 = 0, s2 = 0;
    HAL_StatusTypeDef e1, e2;
    int n;
    uint8_t next = request;
    if (next == 4u)
    {
        request = 0;
        read_drivers();
    }
    if (next == 5u)
    {
        request = 0;
        drv_result[0] = drv_result[1] = 0;
        read_adc_diagnostics();
    }
    if (next == 6u)
    {
        request = 0;
        drv_result[0] = drv_result[1] = 0;
        read_injected_diagnostics();
    }
    if (next == 7u || next == 8u)
    {
        request = 0;
        drv_result[0] = drv_result[1] = 0;
        run_safety_diagnostic((uint8_t)(next - 7u));
    }
    if (next == 1u || next == 2u)
    {
        request = 0;
        cal_mode = 0;
        spin_once(next);
    }
    if (next == 9u || next == 10u)
    {
        request = 0;
        foc_mode = 0;
        cal_once((uint8_t)(next - 8u));
    }
    if (next == 11u || next == 12u)
    {
        request = 0;
        foc_once((uint8_t)(next == 11u ? 2u : 1u), 0u);
    }
    if (next == 13u || next == 14u)
    {
        request = 0;
        foc_once((uint8_t)(next == 13u ? 2u : 1u), 1u);
    }
    if (next == 15u || next == 16u)
    {
        request = 0;
        foc_once((uint8_t)(next == 15u ? 2u : 1u), 2u);
    }
    if (next == 17u || next == 18u)
    {
        request = 0;
        foc_once((uint8_t)(next == 17u ? 2u : 1u), 3u);
    }
    if (next == 19u)
    {
        request = 0;
        dual_live_once(0u);
    }
    if (next == 22u) { request = 0; dual_live_once(1u); }
    if (next == 23u || next == 24u)
    {
        uint16_t saved[2] = {0, 0}; uint32_t sequence = 0;
        int result = -1, valid;
        request = 0;
        if (next == 24u)
            result = (!spin_active && !dual_active && cal_ram_valid) ? joint_cal_save(cal_ram_zero) : 0;
        valid = joint_cal_load(saved, &sequence);
        n = snprintf(report_line, sizeof(report_line),
                     "CALSTORE SAVE=%d VALID=%d SEQ=%lu ZERO=%u,%u RAM=%u\r\n",
                     result, valid, (unsigned long)sequence, saved[0], saved[1], cal_ram_valid);
        if (n > 0 && n < (int)sizeof(report_line))
            (void)CDC_Transmit_FS((uint8_t*)report_line, (uint16_t)n);
        return;
    }
    if (next == 3u) { stop_outputs(); request = 0; }
    if (dual_end_pending)
    {
        n = snprintf(report_line, sizeof(report_line),
                     "DUAL_END RES=%u ERR=%u FLT=%u,%u CYC=%lu,%lu E=%u,%u ZERO=%u,%u\r\n",
                     dual_result, dual_err, safety_test[0].fault, safety_test[1].fault,
                     (unsigned long)d_isr_cycles[0], (unsigned long)d_isr_cycles[1],
                     d_end_e[0], d_end_e[1], d_zero_e[0], d_zero_e[1]);
        if (n > 0 && n < (int)sizeof(report_line) &&
            CDC_Transmit_FS((uint8_t *)report_line, (uint16_t)n) == USBD_OK)
        {
            dual_end_pending = 0;
            last_report = HAL_GetTick();
        }
        return;
    }
    if ((HAL_GetTick() - last_report) < JOINT_DIAGNOSTIC_PERIOD_MS)
        return;
    last_report = HAL_GetTick();
    {
        static uint8_t led_div;
        if (++led_div >= 2u)
        {
            led_div = 0;
            HAL_GPIO_TogglePin(LED_STATUS_GPIO_Port, LED_STATUS_Pin);
        }
    }
    e1 = read_encoder(&hspi1, ENC1_CS_GPIO_Port, ENC1_CS_Pin, &a1, &s1);
    e2 = read_encoder(&hspi3, ENC2_CS_GPIO_Port, ENC2_CS_Pin, &a2, &s2);
    n = snprintf(
        report_line, sizeof(report_line),
        "E1=%s,%u,%X E2=%s,%u,%X LOCK=%u INJ=%u COUNT=%u,%u AVG=%u,%u,%u,%u MIN=%u,%u,%u,%u MAX=%u,%u,%u,%u\r\n",
        e1 == HAL_OK ? "OK" : "BAD", a1, s1, e2 == HAL_OK ? "OK" : "BAD", a2, s2,
        JOINT_ALLOW_OPEN_LOOP_TEST ? 0u : 1u, injected_result, injected_count[0], injected_count[1],
        injected_values[0], injected_values[1], injected_values[2], injected_values[3],
        injected_min[0], injected_min[1], injected_min[2], injected_min[3], injected_max[0],
        injected_max[1], injected_max[2], injected_max[3]);
    if (drv_result[0] || drv_result[1])
        n = snprintf(
            report_line, sizeof(report_line),
            "TEST=%s DRV1=%u:%03X,%03X,%03X,%03X,%03X,%03X[%u%u%u] DRV2=%u:%03X,%03X,%03X,%03X,%03X,%03X[%u%u%u]\r\n",
            JOINT_ALLOW_OPEN_LOOP_TEST ? "ARMED" : "LOCKED", drv_result[0], drv_status[0][0],
            drv_status[0][1], drv_status[0][2], drv_status[0][3], drv_status[0][4],
            drv_status[0][5], drv_enable_read[0], drv_fault_read[0], drv_latch_read[0],
            drv_result[1], drv_status[1][0], drv_status[1][1], drv_status[1][2], drv_status[1][3],
            drv_status[1][4], drv_status[1][5], drv_enable_read[1], drv_fault_read[1],
            drv_latch_read[1]);
    if (adc_diag_result)
        n = snprintf(report_line, sizeof(report_line), "TEST=LOCKED ADC=%u:%u,%u,%u,%u,%u\r\n",
                     adc_diag_result, adc_diag[0], adc_diag[1], adc_diag[2], adc_diag[3],
                     adc_diag[4]);
    if (safety_test_result)
        n = snprintf(report_line, sizeof(report_line),
                     "TEST=LOCKED SAFETY=%u IRQ=%lu,%lu FAULT=%u,%u MOE=%u,%u EN=%u,%u\r\n",
                     safety_test_result, (unsigned long)safety_irq_count[0],
                     (unsigned long)safety_irq_count[1], safety_test[0].fault, safety_test[1].fault,
                     (TIM1->BDTR & TIM_BDTR_MOE) ? 1u : 0u, (TIM8->BDTR & TIM_BDTR_MOE) ? 1u : 0u,
                     HAL_GPIO_ReadPin(M1_DRV_EN_GPIO_Port, M1_DRV_EN_Pin),
                     HAL_GPIO_ReadPin(M2_DRV_EN_GPIO_Port, M2_DRV_EN_Pin));
    if (foc_mode && foc_result)
    {
        if (foc_pos_mode == 2u)
            n = snprintf(report_line, sizeof(report_line),
                         "VEL=M%u RES=%u FLT=%u CYC=%lu RPM=%.1f,%.1f,%.1f IQ=%.2f,%.2f,%.2f\r\n",
                         (unsigned)(spin_axis + 1u), foc_result, safety_test[spin_axis].fault,
                         (unsigned long)foc_isr_cycles,
                         foc_vel_snap[0], foc_vel_snap[1], foc_vel_snap[2],
                         foc_iq_snap[0], foc_iq_snap[1], foc_iq_snap[2]);
        else if (foc_pos_mode == 1u)
            n = snprintf(report_line, sizeof(report_line),
                         "POS=M%u RES=%u FLT=%u CYC=%lu E=%u->%u ERR=%ld,%ld,%ld\r\n",
                         (unsigned)(spin_axis + 1u), foc_result, safety_test[spin_axis].fault,
                         (unsigned long)foc_isr_cycles, foc_start_e, foc_end_e,
                         (long)foc_pos_err_snap[0], (long)foc_pos_err_snap[1], (long)foc_pos_err_snap[2]);
        else
            n = snprintf(report_line, sizeof(report_line),
                         "FOC=M%u RES=%u FLT=%u CYC=%lu E=%u->%u D=%.2f,%.2f,%.3f|%.2f,%.2f,%.3f\r\n",
                         (unsigned)(spin_axis + 1u), foc_result, safety_test[spin_axis].fault,
                         (unsigned long)foc_isr_cycles, foc_start_e, foc_end_e,
                         foc_id_snap[0], foc_iq_snap[0], foc_vq_snap[0],
                         foc_id_snap[2], foc_iq_snap[2], foc_vq_snap[2]);
    }
    else if (cal_mode && cal_result)
        n = snprintf(report_line, sizeof(report_line),
                     "CAL=M%u RES=%u OK=%u FLT=%u ZERO=%u END=%u DELTA=%ld ALN=%d,%d IA=%d,%d IB=%d,%d\r\n",
                     (unsigned)(spin_axis + 1u), cal_result, cal_ok,
                     safety_test[spin_axis].fault, cal_zero_raw, cal_end_raw,
                     (long)cal_delta_counts, cal_align_da, cal_align_db,
                     cal_min_da, cal_max_da, cal_min_db, cal_max_db);
    else if (spin_result)
        n = snprintf(report_line, sizeof(report_line),
                     "M%u PH=%u SPIN=%u FLT=%u FLG=%X STG=%u NF=%u,%u R=%03X,%03X,%03X,%03X,%03X,%03X IRQ=%lu MOE=%u,%u EN=%u,%u\r\n",
                     (unsigned)(spin_axis + 1u), spin_phase_sel, spin_result, safety_test[spin_axis].fault,
                     spin_fault_flags, spin_stage,
                     spin_nfault_pin, spin_nfault_after_delay,
                     spin_drv_regs[0], spin_drv_regs[1], spin_drv_regs[2],
                     spin_drv_regs[3], spin_drv_regs[4], spin_drv_regs[5],
                     (unsigned long)safety_irq_count[spin_axis],
                     (TIM1->BDTR & TIM_BDTR_MOE) ? 1u : 0u,
                     (TIM8->BDTR & TIM_BDTR_MOE) ? 1u : 0u,
                     HAL_GPIO_ReadPin(M1_DRV_EN_GPIO_Port, M1_DRV_EN_Pin),
                     HAL_GPIO_ReadPin(M2_DRV_EN_GPIO_Port, M2_DRV_EN_Pin));
    if (n > 0 && n < (int)sizeof(report_line))
        (void)CDC_Transmit_FS((uint8_t *)report_line, (uint16_t)n);
}

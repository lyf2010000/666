#include "joint_bringup.h"
#include "joint_bringup_config.h"
#include "main.h"
#include "spi.h"
#include "adc.h"
#include "tim.h"
#include "usbd_cdc_if.h"
#include "Sguan_Math.h"
#include "joint_safety.h"
#include <stdio.h>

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
static joint_safety_t safety_test[2];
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

/* Locked-output diagnostic only. A synthetic overcurrent value is used to
 * exercise the same callback and stop path; no gate driver is enabled. */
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
    joint_safety_sample(&safety_test[idx], a, b, HAL_GetTick());
    if (safety_test[idx].state == JOINT_SAFE_FAULT)
    {
        safety_fault_seen = 1;
        stop_outputs();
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

static void spin_once(uint8_t motor)
{
#if JOINT_ALLOW_OPEN_LOOP_TEST
    TIM_HandleTypeDef *tim = motor == 1u ? &htim1 : &htim8;
    GPIO_TypeDef *en_port = motor == 1u ? M1_DRV_EN_GPIO_Port : M2_DRV_EN_GPIO_Port;
    uint16_t en_pin = motor == 1u ? M1_DRV_EN_Pin : M2_DRV_EN_Pin;
    GPIO_TypeDef *fault_port = motor == 1u ? M1_DRV_NFAULT_GPIO_Port : M2_DRV_NFAULT_GPIO_Port;
    uint16_t fault_pin = motor == 1u ? M1_DRV_NFAULT_Pin : M2_DRV_NFAULT_Pin;
    uint32_t start;
    SguanQ angle = 0.0f;
    const SguanQ hz = motor == 1u ? JOINT_M1_ELECTRICAL_HZ : JOINT_M2_ELECTRICAL_HZ;
    const SguanQ direction = motor == 1u ? JOINT_M1_DIRECTION : JOINT_M2_DIRECTION;
    const SguanQ step = 6.2831853f * hz * direction * 0.001f;
    const SguanQ amplitude = motor == 1u ? JOINT_M1_MODULATION : JOINT_M2_MODULATION;
    if (amplitude <= 0.0f || amplitude > JOINT_MAX_MODULATION || hz <= 0.0f ||
        JOINT_TEST_DURATION_MS > JOINT_MAX_DURATION_MS)
        return;
    stop_outputs();
    fault_latched = 0;
    __HAL_TIM_SET_COMPARE(tim, TIM_CHANNEL_1, JOINT_PWM_PERIOD_TICKS / 2u);
    __HAL_TIM_SET_COMPARE(tim, TIM_CHANNEL_2, JOINT_PWM_PERIOD_TICKS / 2u);
    __HAL_TIM_SET_COMPARE(tim, TIM_CHANNEL_3, JOINT_PWM_PERIOD_TICKS / 2u);
    if (HAL_TIM_Base_Start(&htim1) != HAL_OK || HAL_TIM_PWM_Start(tim, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIM_PWM_Start(tim, TIM_CHANNEL_2) != HAL_OK ||
        HAL_TIM_PWM_Start(tim, TIM_CHANNEL_3) != HAL_OK ||
        HAL_TIMEx_PWMN_Start(tim, TIM_CHANNEL_1) != HAL_OK ||
        HAL_TIMEx_PWMN_Start(tim, TIM_CHANNEL_2) != HAL_OK ||
        HAL_TIMEx_PWMN_Start(tim, TIM_CHANNEL_3) != HAL_OK)
        goto finish;
    HAL_GPIO_WritePin(en_port, en_pin, GPIO_PIN_SET);
    HAL_Delay(JOINT_DRIVER_WAKE_MS);
    if (fault_latched || HAL_GPIO_ReadPin(fault_port, fault_pin) == GPIO_PIN_RESET)
        goto finish;
    start = HAL_GetTick();
    while ((HAL_GetTick() - start) < JOINT_TEST_DURATION_MS && request != 3u)
    {
        SguanQ sine, cosine, du, dv, dw;
        if (fault_latched || HAL_GPIO_ReadPin(fault_port, fault_pin) == GPIO_PIN_RESET)
            break;
        math_sin_cos(angle, &sine, &cosine);
        (void)math_svpwm(-amplitude * sine, amplitude * cosine, &du, &dv, &dw);
        if (du < 0.0f || du > 1.0f || dv < 0.0f || dv > 1.0f || dw < 0.0f || dw > 1.0f)
            break;
        __HAL_TIM_SET_COMPARE(tim, TIM_CHANNEL_1, (uint32_t)(du * JOINT_PWM_PERIOD_TICKS));
        __HAL_TIM_SET_COMPARE(tim, TIM_CHANNEL_2, (uint32_t)(dv * JOINT_PWM_PERIOD_TICKS));
        __HAL_TIM_SET_COMPARE(tim, TIM_CHANNEL_3, (uint32_t)(dw * JOINT_PWM_PERIOD_TICKS));
        angle += step;
        if (angle >= 6.2831853f)
            angle -= 6.2831853f;
        if (angle < 0.0f)
            angle += 6.2831853f;
        HAL_Delay(1);
    }
finish:
    stop_outputs();
    (void)HAL_TIMEx_PWMN_Stop(tim, TIM_CHANNEL_1);
    (void)HAL_TIMEx_PWMN_Stop(tim, TIM_CHANNEL_2);
    (void)HAL_TIMEx_PWMN_Stop(tim, TIM_CHANNEL_3);
    (void)HAL_TIM_PWM_Stop(tim, TIM_CHANNEL_1);
    (void)HAL_TIM_PWM_Stop(tim, TIM_CHANNEL_2);
    (void)HAL_TIM_PWM_Stop(tim, TIM_CHANNEL_3);
    (void)HAL_TIM_Base_Stop(&htim1);
#else
    (void)motor;
#endif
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
    hspi1.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;
    hspi3.Init.CLKPolarity = SPI_POLARITY_LOW;
    hspi3.Init.CLKPhase = SPI_PHASE_2EDGE;
    hspi3.Init.BaudRatePrescaler = SPI_BAUDRATEPRESCALER_256;
    if (HAL_SPI_Init(&hspi1) != HAL_OK || HAL_SPI_Init(&hspi3) != HAL_OK)
        Error_Handler();
    HAL_NVIC_SetPriority(EXTI15_10_IRQn, 1, 0);
    HAL_NVIC_EnableIRQ(EXTI15_10_IRQn);
}

void JointBringup_OnUsbPacket(const uint8_t *data, uint32_t length)
{
    if (length >= 4u && data[0] == 'S' && data[1] == 'T' && data[2] == 'O' && data[3] == 'P')
        request = 3u;
    else if (length >= 3u && data[0] == 'G' && data[1] == 'O' && (data[2] == '1' || data[2] == '2'))
        request = (uint8_t)(data[2] - '0');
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

void JointBringup_OnFault(uint16_t pin)
{
    if (pin == M1_DRV_NFAULT_Pin || pin == M2_DRV_NFAULT_Pin)
    {
        fault_latched = 1u;
        if (!driver_diagnostic_active)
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
        spin_once(next);
    }
    if ((HAL_GetTick() - last_report) < JOINT_DIAGNOSTIC_PERIOD_MS)
        return;
    last_report = HAL_GetTick();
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
    if (n > 0 && n < (int)sizeof(report_line))
        (void)CDC_Transmit_FS((uint8_t *)report_line, (uint16_t)n);
}

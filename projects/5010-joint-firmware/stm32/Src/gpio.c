/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    gpio.c
  * @brief   This file provides code for the configuration
  *          of all used GPIO pins.
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "gpio.h"

/* USER CODE BEGIN 0 */

/* USER CODE END 0 */

/*----------------------------------------------------------------------------*/
/* Configure GPIO                                                             */
/*----------------------------------------------------------------------------*/
/* USER CODE BEGIN 1 */

/* USER CODE END 1 */

/** Configure pins as
        * Analog
        * Input
        * Output
        * EVENT_OUT
        * EXTI
*/
void MX_GPIO_Init(void)
{

  GPIO_InitTypeDef GPIO_InitStruct = {0};

  /* GPIO Ports Clock Enable */
  __HAL_RCC_GPIOE_CLK_ENABLE();
  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOF_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(LED_STATUS_GPIO_Port, LED_STATUS_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOA, ENC1_CS_Pin|ENC2_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(M1_DRV_CS_GPIO_Port, M1_DRV_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(M2_DRV_CS_GPIO_Port, M2_DRV_CS_Pin, GPIO_PIN_SET);

  /*Configure GPIO pin Output Level */
  HAL_GPIO_WritePin(GPIOD, M1_DRV_EN_Pin|M2_DRV_EN_Pin, GPIO_PIN_RESET);

  /*Configure GPIO pins : EXP_PE2_Pin EXP_PE3_Pin EXP_PE4_Pin EXP_PE5_Pin
                           EXP_PE6_Pin EXP_PE7_Pin EXP_PE15_Pin EXP_PE0_Pin
                           EXP_PE1_Pin */
  GPIO_InitStruct.Pin = EXP_PE2_Pin|EXP_PE3_Pin|EXP_PE4_Pin|EXP_PE5_Pin
                          |EXP_PE6_Pin|EXP_PE7_Pin|EXP_PE15_Pin|EXP_PE0_Pin
                          |EXP_PE1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOE, &GPIO_InitStruct);

  /*Configure GPIO pin : LED_STATUS_Pin */
  GPIO_InitStruct.Pin = LED_STATUS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LED_STATUS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : EXP_PC14_Pin EXP_ADC_PC2_Pin EXP_ADC_PC3_Pin EXP_ADC_PC4_Pin
                           EXP_ADC_PC5_Pin EXP_PC9_Pin */
  GPIO_InitStruct.Pin = EXP_PC14_Pin|EXP_ADC_PC2_Pin|EXP_ADC_PC3_Pin|EXP_ADC_PC4_Pin
                          |EXP_ADC_PC5_Pin|EXP_PC9_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  /*Configure GPIO pins : IMU_INT1_Pin WIFI_ESTOP_Pin */
  GPIO_InitStruct.Pin = IMU_INT1_Pin|WIFI_ESTOP_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOF, &GPIO_InitStruct);

  /*Configure GPIO pins : EXP_ADC_PA3_Pin EXP_PA10_Pin */
  GPIO_InitStruct.Pin = EXP_ADC_PA3_Pin|EXP_PA10_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : ENC1_CS_Pin ENC2_CS_Pin */
  GPIO_InitStruct.Pin = ENC1_CS_Pin|ENC2_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

  /*Configure GPIO pins : EXP_ADC_PB1_Pin EXP_ADC_PB2_Pin EXP_TIM17_CH1_Pin */
  GPIO_InitStruct.Pin = EXP_ADC_PB1_Pin|EXP_ADC_PB2_Pin|EXP_TIM17_CH1_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

  /*Configure GPIO pin : M1_DRV_CS_Pin */
  GPIO_InitStruct.Pin = M1_DRV_CS_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(M1_DRV_CS_GPIO_Port, &GPIO_InitStruct);

  /*Configure GPIO pins : M2_DRV_CS_Pin M1_DRV_EN_Pin M2_DRV_EN_Pin */
  GPIO_InitStruct.Pin = M2_DRV_CS_Pin|M1_DRV_EN_Pin|M2_DRV_EN_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pins : M1_DRV_NFAULT_Pin M2_DRV_NFAULT_Pin */
  GPIO_InitStruct.Pin = M1_DRV_NFAULT_Pin|M2_DRV_NFAULT_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_IT_FALLING;
  GPIO_InitStruct.Pull = GPIO_PULLUP;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

  /*Configure GPIO pins : EXP_TIM4_CH2_Pin EXP_TIM4_CH3_Pin EXP_TIM4_CH4_Pin EXP_PD2_Pin
                           EXP_PD3_Pin EXP_PD4_Pin EXP_UART2_TX_Pin EXP_UART2_RX_Pin
                           EXP_PD7_Pin */
  GPIO_InitStruct.Pin = EXP_TIM4_CH2_Pin|EXP_TIM4_CH3_Pin|EXP_TIM4_CH4_Pin|EXP_PD2_Pin
                          |EXP_PD3_Pin|EXP_PD4_Pin|EXP_UART2_TX_Pin|EXP_UART2_RX_Pin
                          |EXP_PD7_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOD, &GPIO_InitStruct);

}

/* USER CODE BEGIN 2 */

/* USER CODE END 2 */

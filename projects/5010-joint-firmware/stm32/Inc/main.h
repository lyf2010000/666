/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.h
  * @brief          : Header for main.c file.
  *                   This file contains the common defines of the application.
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

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32g4xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Exported types ------------------------------------------------------------*/
/* USER CODE BEGIN ET */

/* USER CODE END ET */

/* Exported constants --------------------------------------------------------*/
/* USER CODE BEGIN EC */

/* USER CODE END EC */

/* Exported macro ------------------------------------------------------------*/
/* USER CODE BEGIN EM */

/* USER CODE END EM */

/* Exported functions prototypes ---------------------------------------------*/
void Error_Handler(void);

/* USER CODE BEGIN EFP */

/* USER CODE END EFP */

/* Private defines -----------------------------------------------------------*/
#define EXP_PE2_Pin GPIO_PIN_2
#define EXP_PE2_GPIO_Port GPIOE
#define EXP_PE3_Pin GPIO_PIN_3
#define EXP_PE3_GPIO_Port GPIOE
#define EXP_PE4_Pin GPIO_PIN_4
#define EXP_PE4_GPIO_Port GPIOE
#define EXP_PE5_Pin GPIO_PIN_5
#define EXP_PE5_GPIO_Port GPIOE
#define EXP_PE6_Pin GPIO_PIN_6
#define EXP_PE6_GPIO_Port GPIOE
#define LED_STATUS_Pin GPIO_PIN_13
#define LED_STATUS_GPIO_Port GPIOC
#define EXP_PC14_Pin GPIO_PIN_14
#define EXP_PC14_GPIO_Port GPIOC
#define IMU_INT1_Pin GPIO_PIN_9
#define IMU_INT1_GPIO_Port GPIOF
#define OSC_IN_Pin GPIO_PIN_0
#define OSC_IN_GPIO_Port GPIOF
#define OSC_OUT_Pin GPIO_PIN_1
#define OSC_OUT_GPIO_Port GPIOF
#define M1_NTC_ADC_Pin GPIO_PIN_0
#define M1_NTC_ADC_GPIO_Port GPIOC
#define M2_NTC_ADC_Pin GPIO_PIN_1
#define M2_NTC_ADC_GPIO_Port GPIOC
#define EXP_ADC_PC2_Pin GPIO_PIN_2
#define EXP_ADC_PC2_GPIO_Port GPIOC
#define EXP_ADC_PC3_Pin GPIO_PIN_3
#define EXP_ADC_PC3_GPIO_Port GPIOC
#define WIFI_ESTOP_Pin GPIO_PIN_2
#define WIFI_ESTOP_GPIO_Port GPIOF
#define M1_IA_ADC_Pin GPIO_PIN_0
#define M1_IA_ADC_GPIO_Port GPIOA
#define M1_IB_ADC_Pin GPIO_PIN_1
#define M1_IB_ADC_GPIO_Port GPIOA
#define VBUS_ADC_Pin GPIO_PIN_2
#define VBUS_ADC_GPIO_Port GPIOA
#define EXP_ADC_PA3_Pin GPIO_PIN_3
#define EXP_ADC_PA3_GPIO_Port GPIOA
#define ENC1_CS_Pin GPIO_PIN_4
#define ENC1_CS_GPIO_Port GPIOA
#define ENC1_SCK_Pin GPIO_PIN_5
#define ENC1_SCK_GPIO_Port GPIOA
#define ENC1_MISO_Pin GPIO_PIN_6
#define ENC1_MISO_GPIO_Port GPIOA
#define ENC1_MOSI_Pin GPIO_PIN_7
#define ENC1_MOSI_GPIO_Port GPIOA
#define EXP_ADC_PC4_Pin GPIO_PIN_4
#define EXP_ADC_PC4_GPIO_Port GPIOC
#define EXP_ADC_PC5_Pin GPIO_PIN_5
#define EXP_ADC_PC5_GPIO_Port GPIOC
#define M2_IA_ADC_Pin GPIO_PIN_0
#define M2_IA_ADC_GPIO_Port GPIOB
#define EXP_ADC_PB1_Pin GPIO_PIN_1
#define EXP_ADC_PB1_GPIO_Port GPIOB
#define EXP_ADC_PB2_Pin GPIO_PIN_2
#define EXP_ADC_PB2_GPIO_Port GPIOB
#define EXP_PE7_Pin GPIO_PIN_7
#define EXP_PE7_GPIO_Port GPIOE
#define M1_INLA_Pin GPIO_PIN_8
#define M1_INLA_GPIO_Port GPIOE
#define M1_INHA_Pin GPIO_PIN_9
#define M1_INHA_GPIO_Port GPIOE
#define M1_INLB_Pin GPIO_PIN_10
#define M1_INLB_GPIO_Port GPIOE
#define M1_INHB_Pin GPIO_PIN_11
#define M1_INHB_GPIO_Port GPIOE
#define M1_INLC_Pin GPIO_PIN_12
#define M1_INLC_GPIO_Port GPIOE
#define M1_INHC_Pin GPIO_PIN_13
#define M1_INHC_GPIO_Port GPIOE
#define M2_IB_ADC_Pin GPIO_PIN_14
#define M2_IB_ADC_GPIO_Port GPIOE
#define EXP_PE15_Pin GPIO_PIN_15
#define EXP_PE15_GPIO_Port GPIOE
#define EXP_UART3_TX_Pin GPIO_PIN_10
#define EXP_UART3_TX_GPIO_Port GPIOB
#define EXP_UART3_RX_Pin GPIO_PIN_11
#define EXP_UART3_RX_GPIO_Port GPIOB
#define M1_DRV_CS_Pin GPIO_PIN_12
#define M1_DRV_CS_GPIO_Port GPIOB
#define DRV_SPI2_SCK_Pin GPIO_PIN_13
#define DRV_SPI2_SCK_GPIO_Port GPIOB
#define DRV_SPI2_MISO_Pin GPIO_PIN_14
#define DRV_SPI2_MISO_GPIO_Port GPIOB
#define DRV_SPI2_MOSI_Pin GPIO_PIN_15
#define DRV_SPI2_MOSI_GPIO_Port GPIOB
#define M2_DRV_CS_Pin GPIO_PIN_8
#define M2_DRV_CS_GPIO_Port GPIOD
#define M1_DRV_EN_Pin GPIO_PIN_9
#define M1_DRV_EN_GPIO_Port GPIOD
#define M1_DRV_NFAULT_Pin GPIO_PIN_10
#define M1_DRV_NFAULT_GPIO_Port GPIOD
#define M2_DRV_EN_Pin GPIO_PIN_11
#define M2_DRV_EN_GPIO_Port GPIOD
#define M2_DRV_NFAULT_Pin GPIO_PIN_12
#define M2_DRV_NFAULT_GPIO_Port GPIOD
#define EXP_TIM4_CH2_Pin GPIO_PIN_13
#define EXP_TIM4_CH2_GPIO_Port GPIOD
#define EXP_TIM4_CH3_Pin GPIO_PIN_14
#define EXP_TIM4_CH3_GPIO_Port GPIOD
#define EXP_TIM4_CH4_Pin GPIO_PIN_15
#define EXP_TIM4_CH4_GPIO_Port GPIOD
#define M2_INHA_Pin GPIO_PIN_6
#define M2_INHA_GPIO_Port GPIOC
#define M2_INHB_Pin GPIO_PIN_7
#define M2_INHB_GPIO_Port GPIOC
#define M2_INHC_Pin GPIO_PIN_8
#define M2_INHC_GPIO_Port GPIOC
#define EXP_PC9_Pin GPIO_PIN_9
#define EXP_PC9_GPIO_Port GPIOC
#define EXP_I2C2_SDA_Pin GPIO_PIN_8
#define EXP_I2C2_SDA_GPIO_Port GPIOA
#define EXP_I2C2_SCL_Pin GPIO_PIN_9
#define EXP_I2C2_SCL_GPIO_Port GPIOA
#define EXP_PA10_Pin GPIO_PIN_10
#define EXP_PA10_GPIO_Port GPIOA
#define STM_USB_DM_Pin GPIO_PIN_11
#define STM_USB_DM_GPIO_Port GPIOA
#define STM_USB_DP_Pin GPIO_PIN_12
#define STM_USB_DP_GPIO_Port GPIOA
#define SWDIO_Pin GPIO_PIN_13
#define SWDIO_GPIO_Port GPIOA
#define SWCLK_Pin GPIO_PIN_14
#define SWCLK_GPIO_Port GPIOA
#define ENC2_CS_Pin GPIO_PIN_15
#define ENC2_CS_GPIO_Port GPIOA
#define M2_INLA_Pin GPIO_PIN_10
#define M2_INLA_GPIO_Port GPIOC
#define M2_INLB_Pin GPIO_PIN_11
#define M2_INLB_GPIO_Port GPIOC
#define M2_INLC_Pin GPIO_PIN_12
#define M2_INLC_GPIO_Port GPIOC
#define FDCAN1_RX_Pin GPIO_PIN_0
#define FDCAN1_RX_GPIO_Port GPIOD
#define FDCAN1_TX_Pin GPIO_PIN_1
#define FDCAN1_TX_GPIO_Port GPIOD
#define EXP_PD2_Pin GPIO_PIN_2
#define EXP_PD2_GPIO_Port GPIOD
#define EXP_PD3_Pin GPIO_PIN_3
#define EXP_PD3_GPIO_Port GPIOD
#define EXP_PD4_Pin GPIO_PIN_4
#define EXP_PD4_GPIO_Port GPIOD
#define EXP_UART2_TX_Pin GPIO_PIN_5
#define EXP_UART2_TX_GPIO_Port GPIOD
#define EXP_UART2_RX_Pin GPIO_PIN_6
#define EXP_UART2_RX_GPIO_Port GPIOD
#define EXP_PD7_Pin GPIO_PIN_7
#define EXP_PD7_GPIO_Port GPIOD
#define ENC2_SCK_Pin GPIO_PIN_3
#define ENC2_SCK_GPIO_Port GPIOB
#define ENC2_MISO_Pin GPIO_PIN_4
#define ENC2_MISO_GPIO_Port GPIOB
#define ENC2_MOSI_Pin GPIO_PIN_5
#define ENC2_MOSI_GPIO_Port GPIOB
#define UART1_TX_Pin GPIO_PIN_6
#define UART1_TX_GPIO_Port GPIOB
#define UART1_RX_Pin GPIO_PIN_7
#define UART1_RX_GPIO_Port GPIOB
#define EXP_TIM17_CH1_Pin GPIO_PIN_9
#define EXP_TIM17_CH1_GPIO_Port GPIOB
#define EXP_PE0_Pin GPIO_PIN_0
#define EXP_PE0_GPIO_Port GPIOE
#define EXP_PE1_Pin GPIO_PIN_1
#define EXP_PE1_GPIO_Port GPIOE

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

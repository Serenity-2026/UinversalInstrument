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
#include "stm32f1xx_hal.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "FreeRTOS.h"
#include "semphr.h"
extern UART_HandleTypeDef huart1;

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
#define keyUp_Pin GPIO_PIN_13
#define keyUp_GPIO_Port GPIOC
#define KeyDown_Pin GPIO_PIN_14
#define KeyDown_GPIO_Port GPIOC
#define key3_Pin GPIO_PIN_15
#define key3_GPIO_Port GPIOC
#define key4_Pin GPIO_PIN_0
#define key4_GPIO_Port GPIOC
#define led1_Pin GPIO_PIN_1
#define led1_GPIO_Port GPIOC
#define led3_Pin GPIO_PIN_3
#define led3_GPIO_Port GPIOC
#define PA3_EXTI_Pin GPIO_PIN_3
#define PA3_EXTI_GPIO_Port GPIOA
#define PA3_EXTI_EXTI_IRQn EXTI3_IRQn
#define PB12_Pin GPIO_PIN_12
#define PB12_GPIO_Port GPIOB
#define PB13_Pin GPIO_PIN_13
#define PB13_GPIO_Port GPIOB
#define PB14_Pin GPIO_PIN_14
#define PB14_GPIO_Port GPIOB
#define PB15_Pin GPIO_PIN_15
#define PB15_GPIO_Port GPIOB
#define PC6_Pin GPIO_PIN_6
#define PC6_GPIO_Port GPIOC
#define PC7_Pin GPIO_PIN_7
#define PC7_GPIO_Port GPIOC
#define Buzzer_Pin GPIO_PIN_8
#define Buzzer_GPIO_Port GPIOC
#define key1_Pin GPIO_PIN_9
#define key1_GPIO_Port GPIOC
#define key2_Pin GPIO_PIN_8
#define key2_GPIO_Port GPIOA
#define LCD_RS_Pin GPIO_PIN_12
#define LCD_RS_GPIO_Port GPIOC
#define LCD_NSS_Pin GPIO_PIN_2
#define LCD_NSS_GPIO_Port GPIOD
#define LCD_SCK_Pin GPIO_PIN_3
#define LCD_SCK_GPIO_Port GPIOB
#define LCDRst_Pin GPIO_PIN_4
#define LCDRst_GPIO_Port GPIOB
#define LCDBackLight_Pin GPIO_PIN_6
#define LCDBackLight_GPIO_Port GPIOB

/* USER CODE BEGIN Private defines */

/* USER CODE END Private defines */

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

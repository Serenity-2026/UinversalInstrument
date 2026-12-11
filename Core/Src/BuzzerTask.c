/*
 * FileName    : BuzzerTask.c
 * Author      : Admin
 * CreateTime  : 2026-12-11 20:39:16
 * Description :
 */

#include "BuzzerTask.h"
#include "FreeRTOS.h"
#include "portmacro.h"
#include "main.h"
#include <stdbool.h>
#include "semphr.h"
#include "stm32f1xx_hal_gpio.h"
#include "PrintUtil.h"
#include "stm32f1xx_hal_uart.h"
#include <string.h>
//等待按钮按下信号量，即监测到failing
void vBuzzerStartTask(void *pvParameters){
    while (true) {
        xSemaphoreTake(buzzerSoundStartSemphore,portMAX_DELAY);
        HAL_GPIO_WritePin(Buzzer_GPIO_Port, Buzzer_Pin, GPIO_PIN_SET);
        UartTransmitType uartType={&huart1,(uint8_t*)"up\r\n",strlen("up\r\n"),HAL_MAX_DELAY};
        vPrint2Huart(&uartType);
    }
}
//等待按钮抬起信号量，即监测到rising
void vBuzzerStopTask(void *pvParameters){
    while (true) {
        xSemaphoreTake(buzzerSoundStopSemphore,portMAX_DELAY);
        HAL_GPIO_WritePin(Buzzer_GPIO_Port, Buzzer_Pin, GPIO_PIN_RESET);
        UartTransmitType uartType={&huart1,(uint8_t*)"down\r\n",strlen("down\r\n"),HAL_MAX_DELAY};
        vPrint2Huart(&uartType);
    }
}
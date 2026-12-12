/*
 * FileName    : BuzzerTask.c
 * Author      : Admin
 * CreateTime  : 2026-12-11 20:39:16
 * Description :
 */

#include "BuzzerTask.h"
#include "FreeRTOS.h"
#include "projdefs.h"
#include "task.h"
#include "portmacro.h"
#include "main.h"
#include <stdbool.h>
#include "semphr.h"
#include "stm32f1xx_hal_gpio.h"
#include "PrintUtil.h"
#include "stm32f1xx_hal_uart.h"
#include <stdint.h>
#include <string.h>
//等待按钮通知
void vBuzzerTask(void *pvParameters){
    uint32_t sound=0;
    while (true) {
        //等待通知,第一二个参数为收到通知后对tcb中保存的通知值。会在收到通知前后进行按位与上第一二个参数取反的操作，第一个写0表示保留所有值，第二个写全1表示清除所有值
        if(xTaskNotifyWait( 0 , UINT32_MAX, &sound, portMAX_DELAY) == pdTRUE){
             if(sound == 1){
                HAL_GPIO_WritePin(Buzzer_GPIO_Port, Buzzer_Pin, GPIO_PIN_SET);   
             }else{
                HAL_GPIO_WritePin(Buzzer_GPIO_Port, Buzzer_Pin, GPIO_PIN_RESET);   
             }   
        }
    }
}
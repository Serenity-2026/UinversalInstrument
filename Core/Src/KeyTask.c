#include "KeyTask.h"
#include "key.h"
#include "FreeRTOS.h"
#include "task.h"
#include "projdefs.h"
#include "stm32f103xe.h"
#include "stm32f1xx_hal_gpio.h"
#include <stdbool.h>
static KeyInitTypeDef key1;
void vKey1PressCallback(void);
void vKeyTask(void *pvParameters){
     key1.gpiox=GPIOC;
     key1.gpioPin=GPIO_PIN_9;
     key1.vKeyPressCallback=vKey1PressCallback;
     vKeyInit(&key1);
     while (true) {
        vKeyScan(&key1);
        vTaskDelay(pdMS_TO_TICKS(10));
     }
}
void vKey1PressCallback(void){
     //前期测试代码，按下按钮点亮/熄灭led1,pc1
     if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_SET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_RESET);
     }else if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_RESET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_SET);
     }
}


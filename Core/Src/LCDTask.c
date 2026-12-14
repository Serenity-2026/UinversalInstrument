#include "LCDTask.h"
#include "main.h"
#include "projdefs.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_gpio.h"
#include <stdbool.h>
#include <stdint.h>

void vLCDReset(){
    //led复位
    HAL_GPIO_WritePin(LCDRst_GPIO_Port, LCDRst_Pin, GPIO_PIN_RESET);
    HAL_Delay(1);
    HAL_GPIO_WritePin(LCDRst_GPIO_Port, LCDRst_Pin, GPIO_PIN_SET);
    HAL_Delay(5);
}

void vLCDBackLightControl(uint8_t on){
    if(on == 0){
        HAL_GPIO_WritePin(LCDBackLight_GPIO_Port, LCDBackLight_Pin, GPIO_PIN_RESET);
    }
    else if(on == 1){
        HAL_GPIO_WritePin(LCDBackLight_GPIO_Port, LCDBackLight_Pin, GPIO_PIN_SET);
    }
}
void vInitLCD(){
    //点亮lcd背部光源led   
    vLCDBackLightControl(1);
    vLCDReset();
    
}
void vLCDTask(void *pvParameters){
    vInitLCD();
    while (true) {
    
    }
}
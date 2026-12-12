#include "key.h"
#include "projdefs.h"
#include "stm32f1xx_hal_gpio.h"
#include "stdbool.h"
#include "main.h"
void vKeyInit(KeyInitTypeDef* key){
    //初始电压被拉高，设置为1表示弹起
     key->previous=GPIO_PIN_SET;
     key->current=GPIO_PIN_SET;
}
void vKeyScan(KeyInitTypeDef* key){
        key->current=HAL_GPIO_ReadPin(key->gpiox, key->gpioPin);
        //表示按钮被释放
        if(key->current== GPIO_PIN_SET && key->previous==GPIO_PIN_RESET){
            key->vKeyReleaseCallback();
        }
        //表示按钮被按下
        else if(key->current== GPIO_PIN_RESET && key->previous==GPIO_PIN_SET){
            key->vKeyPressCallback();
        }    
        key->previous=key->current;
}


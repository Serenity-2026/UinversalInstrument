#ifndef KEY_H
#define KEY_H
#include "stm32f1xx_hal.h"
#include <stdint.h>


typedef struct{
    //记录过去和现在的按钮状态，1表示按钮弹起，0表示按钮按下
    GPIO_PinState previous;
    GPIO_PinState current;
    //按钮按下后执行函数回调
    void (*vKeyPressCallback)(void);

    void (*vKeyReleaseCallback)(void);
    //按钮信息
    GPIO_TypeDef* gpiox;
    uint16_t gpioPin;  

} KeyInitTypeDef;
void vKeyInit(KeyInitTypeDef* key);
void vKeyScan(KeyInitTypeDef* key);

#endif /* KEY_H */

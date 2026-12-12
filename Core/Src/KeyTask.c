#include "KeyTask.h"
#include "key.h"
#include "FreeRTOS.h"
#include "main.h"
#include "task.h"
#include "projdefs.h"
#include "stm32f103xe.h"
#include "stm32f1xx_hal_gpio.h"
#include <stdbool.h>
void vKey1PressCallback(void);
void vKey2PressCallback(void);
void vKey3PressCallback(void);
void vKey4PressCallback(void);
void vKeyUpPressCallback(void);
void vKeyDownPressCallback(void);
void vKey1ReleaseCallback(void);
void vKey2ReleaseCallback(void);
void vKey3ReleaseCallback(void);
void vKey4ReleaseCallback(void);
void vKeyUpReleaseCallback(void);
void vKeyDownReleaseCallback(void);
static KeyInitTypeDef keyInitTypes[]={
   {.gpiox = key1_GPIO_Port,.gpioPin = key1_Pin,.vKeyPressCallback = vKey1PressCallback,.vKeyReleaseCallback = vKey1ReleaseCallback},
   {.gpiox = key2_GPIO_Port,.gpioPin = key2_Pin,.vKeyPressCallback = vKey2PressCallback,.vKeyReleaseCallback = vKey2ReleaseCallback},
   {.gpiox = key3_GPIO_Port,.gpioPin = key3_Pin,.vKeyPressCallback = vKey3PressCallback,.vKeyReleaseCallback = vKey3ReleaseCallback},
   {.gpiox = key4_GPIO_Port,.gpioPin = key4_Pin,.vKeyPressCallback = vKey4PressCallback,.vKeyReleaseCallback = vKey4ReleaseCallback},
   {.gpiox = keyUp_GPIO_Port,.gpioPin = keyUp_Pin,.vKeyPressCallback = vKeyUpPressCallback,.vKeyReleaseCallback = vKeyUpReleaseCallback},
   {.gpiox = KeyDown_GPIO_Port,.gpioPin = KeyDown_Pin,.vKeyPressCallback = vKeyDownPressCallback,.vKeyReleaseCallback = vKeyDownReleaseCallback},
}; 
void vKeyTask(void *pvParameters){
      const TaskHandle_t buzzerTaskHandle = pvParameters;
      configASSERT(buzzerTaskHandle != NULL);
      //上次按键情况，初始为没有按下
      bool lastAnyPressed = false;
      int initSize=sizeof(keyInitTypes)/sizeof(keyInitTypes[0]);
      for(int i=0;i<initSize;i++){
         vKeyInit(&(keyInitTypes[i]));
      }
      while (true) {
         bool currentAnyPressed = false; 
         for(int i=0;i<initSize;i++){
            vKeyScan(&keyInitTypes[i]);
            if(HAL_GPIO_ReadPin(keyInitTypes[i].gpiox, keyInitTypes[i].gpioPin) == GPIO_PIN_RESET){
               currentAnyPressed = true;
            }
         }
         //按键状态不相等时才发通知
         if(currentAnyPressed != lastAnyPressed){
               xTaskNotify(buzzerTaskHandle, currentAnyPressed?1:0, eSetValueWithOverwrite);
         }
         lastAnyPressed = currentAnyPressed;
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
void vKey2PressCallback(void){
     //前期测试代码，按下按钮点亮/熄灭led1,pc1
     if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_SET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_RESET);
     }else if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_RESET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_SET);
     }
}
void vKey3PressCallback(void){
     //前期测试代码，按下按钮点亮/熄灭led1,pc1
     if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_SET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_RESET);
     }else if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_RESET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_SET);
     }
}
void vKey4PressCallback(void){
     //前期测试代码，按下按钮点亮/熄灭led1,pc1
     if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_SET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_RESET);
     }else if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_RESET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_SET);
     }
}
void vKeyUpPressCallback(void){
     //前期测试代码，按下按钮点亮/熄灭led1,pc1
     if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_SET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_RESET);
     }else if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_RESET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_SET);
     }
}
void vKeyDownPressCallback(void){
     //前期测试代码，按下按钮点亮/熄灭led1,pc1
     if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_SET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_RESET);
     }else if(HAL_GPIO_ReadPin(GPIOC,GPIO_PIN_1) == GPIO_PIN_RESET){
        HAL_GPIO_WritePin(GPIOC,GPIO_PIN_1,GPIO_PIN_SET);
     }
}
void vKey1ReleaseCallback(void){

}
void vKey2ReleaseCallback(void){

}
void vKey3ReleaseCallback(void){

}
void vKey4ReleaseCallback(void){

}
void vKeyUpReleaseCallback(void){

}
void vKeyDownReleaseCallback(void){

}
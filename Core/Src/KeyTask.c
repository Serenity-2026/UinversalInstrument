#include "KeyTask.h"
#include "SignalGenerator.h"
#include "LCDTask.h"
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
/**
 * @brief 每 10 ms 扫描按键并执行按键回调。启用蜂鸣器时同步通知按键状态。
 * @param[in] pvParameters 蜂鸣器任务句柄。未创建蜂鸣器任务时传 NULL。
 * @return 任务持续运行，不返回。
 */
void vKeyTask(void *pvParameters){
      const TaskHandle_t buzzerTaskHandle = pvParameters;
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
         // 上电等待万用表邮箱的首个有效 VDDA，之后只在发生器设置改变时重新配置输出。
         vSignalGeneratorUpdate();
         // 没有蜂鸣器任务时只跳过通知，按键扫描、LED 和菜单操作照常执行。
         if(buzzerTaskHandle != NULL && currentAnyPressed != lastAnyPressed){
               xTaskNotify(buzzerTaskHandle, currentAnyPressed?1:0, eSetValueWithOverwrite);
         }
         lastAnyPressed = currentAnyPressed;
         vTaskDelay(pdMS_TO_TICKS(10));
     }
}
void vKey1PressCallback(void){
    HAL_GPIO_TogglePin(led1_GPIO_Port, led1_Pin);
    vLCDSelectPanel(1);
}
void vKey2PressCallback(void){
    HAL_GPIO_TogglePin(led1_GPIO_Port, led1_Pin);
    vLCDSelectPanel(2);
}
void vKey3PressCallback(void){
    HAL_GPIO_TogglePin(led1_GPIO_Port, led1_Pin);
    vLCDSelectPanel(3);
}
void vKey4PressCallback(void){
    HAL_GPIO_TogglePin(led1_GPIO_Port, led1_Pin);
    vLCDSelectPanel(4);
}
void vKeyUpPressCallback(void){
    HAL_GPIO_TogglePin(led1_GPIO_Port, led1_Pin);
    vLCDAdjustPanel(+1);
}
void vKeyDownPressCallback(void){         
    HAL_GPIO_TogglePin(led1_GPIO_Port, led1_Pin);
    vLCDAdjustPanel(-1);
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

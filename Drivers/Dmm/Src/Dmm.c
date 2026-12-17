/*
 * FileName    : Dmm.c
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:00
 * Description : 数字万用表模块，用于测量电阻、电压
 */

#include "Dmm.h"
#include "FreeRTOS.h"
#include "PrintUtil.h"
#include "main.h"
#include "portmacro.h"
#include "stm32f1xx_hal_adc.h"
#include "stm32f1xx_hal_adc_ex.h"
#include "stm32f1xx_hal_tim.h"
#include <stdalign.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
extern ADC_HandleTypeDef hadc1;
extern TIM_HandleTypeDef htim3;
QueueHandle_t emailBox4Dmm;
alignas(4) static volatile uint16_t adcBuf[DMM_ADC_SAMPLES];
void vDmmInit(void){
    emailBox4Dmm=xQueueCreate(1, sizeof(DmmData));
    //启动adc1与timer4
    //校准adc
    HAL_ADCEx_Calibration_Start(&hadc1);
    //以dma方式启动adc
    HAL_ADC_Start_DMA(&hadc1, (uint32_t* )adcBuf,sizeof(adcBuf)/sizeof(adcBuf[0]));
    //注入外部启动信号
    HAL_TIM_Base_Start(&htim3);


}
DmmData xGetDmmData(void){
    DmmData data={0};
    xQueuePeek(emailBox4Dmm,&data,0);
    return data;
}
// 读取数字万用表的挡位信息
static uint8_t GetDMMRange(void)
{
    if(HAL_GPIO_ReadPin(PB12) == GPIO_PIN_SET){
        return 0; // 50V挡
    }
    else if(HAL_GPIO_ReadPin(PB13) == GPIO_PIN_SET){
        return 1; // 10V挡
    }
    else if(HAL_GPIO_ReadPin(PB14) == GPIO_PIN_SET){
        return 2; // 2V挡
    }
    else if(HAL_GPIO_ReadPin(PC7) == GPIO_PIN_SET){
        return 6; // 1M欧姆挡
    }
    else if(HAL_GPIO_ReadPin(PC6) == GPIO_PIN_SET){
        return 5; // 100k欧姆挡
    }
    else if(HAL_GPIO_ReadPin(PB15) == GPIO_PIN_SET){
        return 4; // 10k欧姆挡
    }
    else{
        return 3; // 1k欧姆挡
    }
}
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc){
  if(hadc->Instance==ADC1){
        //采样结束
        float cnt=0;
        for(int i=0;i<DMM_ADC_SAMPLES;i++){
            cnt+=adcBuf[i];
        }
         BaseType_t woken = pdFALSE;
         DmmData data={.range=0,.result=cnt/DMM_ADC_SAMPLES};
        xQueueOverwriteFromISR(emailBox4Dmm, &data , &woken);
        portYIELD_FROM_ISR(woken);
  }
}       



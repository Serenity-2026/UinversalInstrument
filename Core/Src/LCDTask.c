#include "LCDTask.h"
#include "main.h"
#include "portmacro.h"
#include "projdefs.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_def.h"
#include "stm32f1xx_hal_gpio.h"
#include "stm32f1xx_hal_spi.h"
#include <stdbool.h>
#include <stdint.h>
#include "57.h"




extern SemaphoreHandle_t lcdDMAHandle;

void vLCDReset();
void vLCDBackLightControl(uint8_t on);
void vInitLCD();
void vLCDTask(void *pvParameters);
void vLCDOn();
void vSendData(uint8_t *data,uint32_t size);
//设置lcd显示行数，即列宽
void vSetLCDDisplayRow(uint16_t start,uint16_t end);
//设置lcd显示列数，即行宽
void vSetLCDDisplayHeight(uint16_t start,uint16_t end);


extern SPI_HandleTypeDef hspi1;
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
    //重置lcd
    vLCDReset();
    
}
void vLCDTask(void *pvParameters){
    vLCDOn();
    //lcd大小:320*240
    vSetLCDDisplayRow(0, 319);
    vSetLCDDisplayHeight(0, 239);
    while (true) {
        vSendCommand(0x2c);
        vSendData((uint8_t* )image_57_data,76800*2);
    }
}
void vLCDOn(){
     vInitLCD();
     //输入命令开机，退出睡眠模式
     vSendCommand(0x11);
     //延时等待开机
     HAL_Delay(125);
     //发送命令准备设置rgb格式
    vSendCommand(0x3a);
    uint8_t dataToSend[10];
    dataToSend[0]=0x55;
    //rgb格式设置为565，两个2字节表示1个像素
    vSendData(dataToSend,1);
    vSendCommand(0x29);
}
void vSendCommand(uint8_t cmd){
     HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin,GPIO_PIN_RESET);
     //rs设置为命令模式，0命令模式，1是数据模式
     HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_RESET);
     HAL_SPI_Transmit(&hspi1, &cmd, 1, HAL_MAX_DELAY);
     HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin,GPIO_PIN_SET);   
}
void vSendData(uint8_t *data,uint32_t size){
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin,GPIO_PIN_RESET);
     //rs设置为数据模式，0命令模式，1是数据模式
     HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_SET);
      while (size > 0) {
        uint16_t chunk = size > 32768 ? 32768 : (uint16_t)size;
        //修改为dma方式,减少内存负载
        HAL_SPI_Transmit_DMA(&hspi1, data, chunk);
        xSemaphoreTake(lcdDMAHandle,portMAX_DELAY);
        data += chunk;
        size -= chunk;
    }
     HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin,GPIO_PIN_SET);   
}
void vSetLCDDisplayRow(uint16_t start,uint16_t end){
    uint8_t dataToSend[4];
    vSendCommand(0x2b);
    dataToSend[0] = (uint8_t)(start >> 8);
    dataToSend[1] = (uint8_t)start;
    dataToSend[2] = (uint8_t)(end >> 8);
    dataToSend[3] = (uint8_t)end;
    vSendData(dataToSend, 4);
}
void vSetLCDDisplayHeight(uint16_t start,uint16_t end){
    uint8_t dataToSend[4];
    vSendCommand(0x2a);
    dataToSend[0] = (uint8_t)(start >> 8);
    dataToSend[1] = (uint8_t)start;
    dataToSend[2] = (uint8_t)(end >> 8);
    dataToSend[3] = (uint8_t)end;
    vSendData(dataToSend, 4);
}
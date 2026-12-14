#include "LCDTask.h"
#include "main.h"
#include "projdefs.h"
#include "stm32f1xx_hal.h"
#include "stm32f1xx_hal_def.h"
#include "stm32f1xx_hal_gpio.h"
#include "stm32f1xx_hal_spi.h"
#include <stdbool.h>
#include <stdint.h>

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
    //设置行列范围
    vSendCommand(0x2b);
    uint8_t buf[]={0x00,0x9b,0x00,0xa4};
    vSendData(buf, 4);
    vSendCommand(0x2a);
    buf[1]=0x73;
    buf[3]=0x7c;
    vSendData(buf, 4);
    vSendCommand(0x2c);
    uint16_t image[100]={[0 ... 49]=0x00f8,[50 ... 99]=0xe007};
    vSendData((uint8_t* )image,200);
    while (true) {
    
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
void vSendData(uint8_t *data,int size){
    HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin,GPIO_PIN_RESET);
     //rs设置为数据模式，0命令模式，1是数据模式
     HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_SET);
     HAL_SPI_Transmit(&hspi1, data, size, HAL_MAX_DELAY);
     HAL_GPIO_WritePin(LCD_NSS_GPIO_Port, LCD_NSS_Pin,GPIO_PIN_SET);   
}
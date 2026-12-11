#include "MonitorTask.h"
#include "FreeRTOS.h"
#include "main.h"
#include "portable.h"
#include "projdefs.h"
#include "stm32f1xx_hal_def.h"
#include "stm32f1xx_hal_uart.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "task.h"
#include "PrintUtil.h"
void vMonitorMemory(void *pvParameters){
    while (true) {
        size_t currentHeapSize = xPortGetFreeHeapSize();
        size_t minHeapSize = xPortGetMinimumEverFreeHeapSize();
        char buffer[64]={0};
        sniprintf(buffer, sizeof(buffer)-1, "currentHeapSize:%d, minHeapSize:%d \r\n", currentHeapSize,minHeapSize);
        UartTransmitType uartTransmitType={&huart1,(uint8_t*)buffer,strlen(buffer),HAL_MAX_DELAY};
        vPrint2Huart(&uartTransmitType);
        //每2s发送一次内存使用情况
        vTaskDelay(pdMS_TO_TICKS(2000));

    } 
}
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
#include "Dmm.h"
void vMonitorMemory(void *pvParameters){
    while (true) {
        size_t currentHeapSize = xPortGetFreeHeapSize();
        size_t minHeapSize = xPortGetMinimumEverFreeHeapSize();
        UartMessage uartMessage={.data={0}};
        sniprintf(uartMessage.data, sizeof(uartMessage.data), "currentHeapSize:%u, minHeapSize:%u \r\n", currentHeapSize,minHeapSize);
        UartMessage uartMessage1={.data={0}};
        DmmData data = xGetDmmData();
        snprintf(uartMessage1.data, sizeof(uartMessage1.data),
         "range:%d, value:%.5f %s\r\n",
         data.range,
         data.result,
         data.range <= 2 ? "V" : "ohm");
        vPrint2Huart(&uartMessage);
        vPrint2Huart(&uartMessage1);
        //每2s发送一次内存使用情况
        vTaskDelay(pdMS_TO_TICKS(2000));
    } 
}
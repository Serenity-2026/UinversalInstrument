/*
 * FileName    : GateKeeperTask.c
 * Author      : Admin
 * CreateTime  : 2026-12-15 23:28:35
 * Description :
 */

#include "GateKeeperTask.h"
#include "FreeRTOS.h"
#include "main.h"
#include "portmacro.h"
#include "projdefs.h"
#include "stm32f1xx_hal_uart.h"
#include "task.h"
#include "queue.h"
#include <stdint.h>
#include <string.h>
extern QueueHandle_t uartGateKeeper;
void vGateKeeperTask(void *pvParameter){
    for(;;){
        char buffer[100]={0};
        xQueueReceive(uartGateKeeper,buffer, portMAX_DELAY);
        HAL_UART_Transmit(&huart1, (uint8_t *)buffer, strlen(buffer), portMAX_DELAY);
    }
}
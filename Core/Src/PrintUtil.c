#include "PrintUtil.h"
#include "stm32f1xx_hal.h"
#include <stdint.h>
#include <sys/types.h>
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
extern QueueHandle_t uartGateKeeper;
void vPrint2Huart(UartMessage *uartMessage){
    //性能损耗高，弃用
    // vTaskSuspendAll();
    // HAL_UART_Transmit(uartTransmitType->huart,uartTransmitType->pData,uartTransmitType->size,uartTransmitType->timeout);
    // xTaskResumeAll();
    xQueueSend(uartGateKeeper,uartMessage, portMAX_DELAY);

}
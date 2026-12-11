#include "PrintUtil.h"
#include "stm32f1xx_hal.h"
#include <stdint.h>
#include <sys/types.h>
#include "FreeRTOS.h"
#include "task.h"


void vPrint2Huart(UartTransmitType *uartTransmitType){
    vTaskSuspendAll();
    HAL_UART_Transmit(uartTransmitType->huart,uartTransmitType->pData,uartTransmitType->size,uartTransmitType->timeout);
    xTaskResumeAll();
}
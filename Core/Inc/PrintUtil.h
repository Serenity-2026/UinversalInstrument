#ifndef PRINTUTIL_H
#define PRINTUTIL_H

#include "stm32f1xx_hal.h"
#include <stdint.h>
typedef struct{
    UART_HandleTypeDef *huart;
    uint8_t* pData;
    uint16_t size;
    uint32_t timeout;
} UartTransmitType;
void vPrint2Huart(UartTransmitType *uartTransmitType);
#endif /* PRINTUTIL_H */

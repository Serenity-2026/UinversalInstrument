#ifndef PRINTUTIL_H
#define PRINTUTIL_H

#include "stm32f1xx_hal.h"
#include <stdint.h>
// typedef struct{
//     UART_HandleTypeDef *huart;
//     uint8_t* pData;
//     uint16_t size;
//     uint32_t timeout;
// } UartTransmitType;
typedef struct {
    char data[100];
}UartMessage;
void vPrint2Huart(UartMessage *uartMessage);
#endif /* PRINTUTIL_H */

/*
 * FileName    : LCDTask.h
 * Author      : Admin
 * CreateTime  : 2026-12-12 18:01:32
 * Description :
 */

#ifndef LCDTASK_H
#define LCDTASK_H
#include <stdint.h>
void vLCDTask(void *pvParameters);
void vLCDReset(void);
void vInitLCD(void);
void vLCDOn(void);
void vSendCommand(uint8_t cmd);
void vSendData(uint8_t *data,uint32_t size);
#endif /* LCDTASK_H */

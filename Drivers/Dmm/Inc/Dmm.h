/*
 * FileName    : Dmm.h
 * Author      : Admin
 * CreateTime  : 2026-12-17 13:16:16
 * Description :
 */

#ifndef DMM_H
#define DMM_H
#define DMM_ADC_SAMPLES 8U
#include "main.h"
typedef struct{
    //档位
    uint8_t range;
    //测量结果
    float result;
} DmmData;


void vDmmInit(void);

DmmData xGetDmmData(void);

#endif /* DMM_H */

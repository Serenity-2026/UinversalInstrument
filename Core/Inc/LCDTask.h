/*
 * FileName    : LCDTask.h
 * Author      : Admin
 * CreateTime  : 2026-12-12 18:01:32
 * Description : LCD 刷新任务及 ADC 采样完成后的通知接口
 */

#ifndef LCDTASK_H
#define LCDTASK_H
#include "FreeRTOS.h"
#include "Dmm.h"

/**
 * @brief ADC 中断写完邮箱后调用。按显示精度比较读数，通知 LCD 哪个区域要刷新。
 * @param[in] data 本次写入邮箱的测量数据地址，只在本次调用中读取。
 * @param[in,out] woken 中断中的任务切换标志地址，与写邮箱操作共用。
 * @return 无返回值。调用者传入 &woken，并在中断结束前用 woken 的值判断是否切换任务。
 */
void vLCDNotifyDmmFromISR(const DmmData *data, BaseType_t *woken);

/**
 * @brief FreeRTOS 的 LCD 任务入口，等待刷新事件并读取邮箱，更新屏幕底部。
 * @param[in] pvParameters 创建任务时传入的参数，本项目传 NULL。
 * @return 任务持续运行，不返回。
 */
void vLCDTask(void *pvParameters);
#endif /* LCDTASK_H */

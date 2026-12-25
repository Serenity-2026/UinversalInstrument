/*
 * FileName    : LCDTask.h
 * Author      : Admin
 * CreateTime  : 2026-12-12 18:01:32
 * Description : LCD 刷新任务、面板按键和 ADC 采样通知接口
 */

#ifndef LCDTASK_H
#define LCDTASK_H
#include "FreeRTOS.h"
#include "Dmm.h"

/**
 * @brief 按键任务调用，切换右侧面板或移动当前面板的光标。
 * @param[in] number 面板编号 1 至 4。尚未绑定面板的键只取消原选中状态。
 * @return 无返回值。通过事件组通知 LCD 任务刷新变化的面板。
 */
void vLCDSelectPanel(unsigned number);

/**
 * @brief 按键任务调用，调整当前选中的参数。
 * @param[in] direction 上键传 +1，下键传 -1。
 * @return 无返回值。未选中面板时忽略按键。
 */
void vLCDAdjustPanel(int direction);

/**
 * @brief ADC 中断写完邮箱后调用。按显示精度比较读数，通知 LCD 哪个区域要刷新。
 * @param[in] data 本次写入邮箱的测量数据地址，只在本次调用中读取。
 * @param[in,out] woken 中断中的任务切换标志地址，与写邮箱操作共用。
 * @return 无返回值。调用者传入 &woken，并在中断结束前用 woken 的值判断是否切换任务。
 */
void vLCDNotifyDmmFromISR(const DmmData *data, BaseType_t *woken);

// ADC3 采完一帧后通知 LCD 任务，采样数据仍保存在双缓冲区中。
void vLCDNotifyWaveformFromISR(void);

/**
 * @brief FreeRTOS 的 LCD 任务入口，按事件更新触发电平、底部读数和右侧面板。
 * @param[in] pvParameters 创建任务时传入的参数，本项目传 NULL。
 * @return 任务持续运行，不返回。
 */
void vLCDTask(void *pvParameters);
#endif /* LCDTASK_H */

/*
 * FileName    : BuzzerTask.h
 * Author      : Admin
 * CreateTime  : 2026-12-11 16:47:33
 * Description : 蜂鸣器头文件,引脚为pc8。按钮被点击后（检测到按下）pc8输出1发出声音，抬起手后停止
 */

#ifndef BUZZERTASK_H
#define BUZZERTASK_H


void vBuzzerStartTask(void *pvParameters);

void vBuzzerStopTask(void *pvParameters);



#endif /* BUZZERTASK_H */

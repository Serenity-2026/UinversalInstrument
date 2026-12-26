#ifndef SIGNAL_GENERATOR_H
#define SIGNAL_GENERATOR_H

// 调度器启动前只准备正弦电压表，此时万用表邮箱尚未创建。
void vSignalGeneratorInit(void);

// 每轮按键扫描后调用。首次取得 VDDA 或发生器设置变化时更新 DAC1 输出。
void vSignalGeneratorUpdate(void);

#endif

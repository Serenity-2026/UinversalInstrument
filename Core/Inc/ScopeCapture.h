#ifndef SCOPE_CAPTURE_H
#define SCOPE_CAPTURE_H

#include <stdbool.h>

// 初始化时准备第一帧。PA3 上升沿到来之前 TIM8 保持停止。
void ScopeCapture_Init(void);
// 由按键任务调用。单次模式完成一帧后保持，切回自动模式时重新等待触发。
void ScopeCapture_SetSingleShot(bool singleShot);
void ScopeCapture_TriggerFromISR(void);
void ScopeCapture_CompleteFromISR(void);

#endif

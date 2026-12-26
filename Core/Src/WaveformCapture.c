#include "WaveformCapture.h"
#include "LCDTask.h"
#include "RunModePanel.h"
#include "ScalePanel.h"
#include "main.h"
#include "task.h"
#include "timers.h"
#include <stdalign.h>

// 自动模式的触发超时，单位为 ms。慢档一帧可能超过 100 ms，采集期间回调会跳过触发。
#define WAVEFORM_TRIGGER_TIMEOUT_MS 100U
// STM32F103RC 数据手册表 59，ADC3 采样时间为 1.5 周期时，外部触发间隔至少为 17 个 ADC 时钟。
#define ADC_TRIGGER_CYCLES 17U

extern ADC_HandleTypeDef hadc3;
extern TIM_HandleTypeDef htim8;
//NOT_READY	0	尚未初始化完成
//WAITING_EDGE	1	等待触发上升沿
//SAMPLING	2	正在采集波形
//FRAME_HELD	3	单次采集完成，保持波形
typedef enum { 
    NOT_READY, 
    WAITING_EDGE, 
    SAMPLING, 
    FRAME_HELD } CaptureState;
static volatile CaptureState state;
static TimerHandle_t triggerTimer;
static volatile TickType_t lastTriggerTick;

// DMA 每次只写一行。自动模式下交替使用两行，上一帧在下一帧采集期间仍可读取。
alignas(4) static volatile uint16_t rawData[2][WAVEFORM_SAMPLE_COUNT];
// 每一行数据各自保存采集时的采样率，切换档位不会改变已经采完的帧。
static volatile float frameSampleRate[2];
static volatile uint32_t completedFrames;

// 按键任务算好下一帧的参数。采集中连续换档时，只保留最后一次设置。
static volatile uint32_t nextPsc;
static volatile uint32_t nextArr;

// 只在 TIM8 停止且 ADC3 没有等待外部触发时调用。
static void vApplySampleRate(void)
{
    if (htim8.Instance->PSC == nextPsc && htim8.Instance->ARR == nextArr) {
        return;
    }

    __HAL_TIM_SET_PRESCALER(&htim8, nextPsc);
    __HAL_TIM_SET_AUTORELOAD(&htim8, nextArr);
    // TIM8 开启了预装载。手动产生更新事件，让第一个采样间隔就使用新参数。
    // 更新事件也会输出 TRGO，所以要在启动 ADC3 DMA 之前执行，避免多采一个点。
    htim8.Instance->EGR = TIM_EGR_UG;
    __HAL_TIM_CLEAR_FLAG(&htim8, TIM_FLAG_UPDATE);
}

void vWaveformSetSampleRate(uint32_t sampleRate)
{
    if (sampleRate == 0U) {
        return;
    }

    // 本项目 APB2 不分频，TIM8 时钟等于 PCLK2（8 MHz），ADC 时钟为 4 MHz。
    uint32_t timerClock = HAL_RCC_GetPCLK2Freq();
    uint32_t adcClock = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_ADC);
    uint32_t maxSampleRate = adcClock / ADC_TRIGGER_CYCLES;
    if (sampleRate > maxSampleRate) {
        sampleRate = maxSampleRate;
    }

    // ARR + 1 = TIM8 时钟 / (PSC + 1) / 采样率。先尝试 PSC = 0，按最近的整数周期取值。
    uint32_t psc = 0;
    float clocksPerSample = (float)timerClock / sampleRate;
    uint32_t arr = (uint32_t)(clocksPerSample + 0.5f) - 1U;
    // PSC 和 ARR 都是 16 位。低采样率下若 ARR 放不下，就增加预分频再计算。
    while (arr > UINT16_MAX) {
        ++psc;
        float timerCounts = clocksPerSample / (psc + 1U);
        arr = (uint32_t)(timerCounts + 0.5f) - 1U;
    }

    // 防止 EXTI3 或 DMA 完成中断在两个参数写到一半时使用它们。
    taskENTER_CRITICAL();
    nextPsc = psc;
    nextArr = arr;
    if (state != SAMPLING) {
        vApplySampleRate();
    }
    taskEXIT_CRITICAL();
}

// 从 TIM8 寄存器反算实际采样率，保留分频取整后的小数部分。
static float fWaveformGetSampleRate(void)
{
    uint32_t psc = htim8.Instance->PSC;
    uint32_t arr = htim8.Instance->ARR;
    float counterClock = (float)HAL_RCC_GetPCLK2Freq() / (psc + 1U);
    return counterClock / (arr + 1U);
}

// 软件定时器回调在 FreeRTOS 定时器服务任务中执行。
static void vTriggerTimeoutCallback(TimerHandle_t timer)
{
    (void)timer;
    // 检查状态和触发 EXTI3 要连在一起，防止中途 PA3 上升沿已经启动了一帧。
    taskENTER_CRITICAL();
    TickType_t elapsedTicks = xTaskGetTickCount() - lastTriggerTick;
    // 复位命令可能还在队列中。再核对一次时间，避免旧的超时回调提前触发。
    if (RunModePanel_GetMode() == RUN_MODE_AUTO && state == WAITING_EDGE &&
        elapsedTicks >= pdMS_TO_TICKS(WAVEFORM_TRIGGER_TIMEOUT_MS)) {
        // 软件置位 EXTI3，退出临界区后和真实上升沿走同一个中断入口。
        __HAL_GPIO_EXTI_GENERATE_SWIT(PA3_EXTI_Pin);
    }
    taskEXIT_CRITICAL();
}

static void waitForEdge(void)
{
    // 禁用 NVIC 期间 EXTI 仍会记录边沿。清掉两处挂起标志，避免旧边沿触发下一帧。
    __HAL_GPIO_EXTI_CLEAR_IT(PA3_EXTI_Pin);
    HAL_NVIC_ClearPendingIRQ(PA3_EXTI_EXTI_IRQn);
    state = WAITING_EDGE;
    HAL_NVIC_EnableIRQ(PA3_EXTI_EXTI_IRQn);
}
// 先关闭 EXTI3，完成 ADC3 校准和软件定时器初始化后再允许触发。
void vWaveformInit(void)
{
    HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
    // ADC3 校准前就按面板默认时间档位配置 TIM8，首次触发也使用动态采样率。
    vScalePanelApplySampleRate();
    if (HAL_ADCEx_Calibration_Start(&hadc3) != HAL_OK) {
        Error_Handler();
    }
    // pdTRUE 表示自动重装，即使 PA3 一直没有上升沿，也能周期性采集。
    TickType_t timeoutTicks = pdMS_TO_TICKS(WAVEFORM_TRIGGER_TIMEOUT_MS);
    triggerTimer = xTimerCreate("Trigger", timeoutTicks, pdTRUE, NULL, vTriggerTimeoutCallback);
    configASSERT(triggerTimer != NULL);

    // main 中调度器还没有启动，先把启动命令放入定时器命令队列。
    lastTriggerTick = xTaskGetTickCount();
    if (xTimerStart(triggerTimer, 0) != pdPASS) {
        Error_Handler();
    }
    waitForEdge();
}
// PA3 上升沿和软件强制触发都会进入这里，启动一帧采集。
void HAL_GPIO_EXTI_Callback(uint16_t gpioPin)
{
    if (gpioPin != PA3_EXTI_Pin) {
        return;
    }
    if (state != WAITING_EDGE) {
        // 不是等待中断状态则关闭exti处理，避免一直触发
        HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
        return;
    }

    // 双缓冲数组解决lcd绘制时dma开始写入下一次数据导致的数据覆盖问题
    state = SAMPLING;
    // &1==%2，偶数是0奇数是1，第一帧数据写入0，随后写入1，写入0...
    volatile uint16_t *target = rawData[completedFrames & 1U];
    if (HAL_ADC_Start_DMA(&hadc3, (uint32_t *)target, WAVEFORM_SAMPLE_COUNT) != HAL_OK) {
        Error_Handler();
    }

    // 关闭EXTI3和半传输中断，防止重复触发
    HAL_NVIC_DisableIRQ(PA3_EXTI_EXTI_IRQn);
    __HAL_DMA_DISABLE_IT(hadc3.DMA_Handle, DMA_IT_HT);

    //启动定时器转换波形
    __HAL_TIM_SET_COUNTER(&htim8, 0);
    if (HAL_TIM_Base_Start(&htim8) != HAL_OK) {
        Error_Handler();
    }

    // 先启动 TIM8，再复位软件定时器，尽量缩短触发到第一个采样点的延迟。
    // 如果命令队列已满，回调仍会根据 lastTriggerTick 跳过过早的触发，等下次自动重装。
    lastTriggerTick = xTaskGetTickCountFromISR();
    BaseType_t woken = pdFALSE;
    if (xTimerResetFromISR(triggerTimer, &woken) == pdPASS) {
        portYIELD_FROM_ISR(woken);
    }
}
// adc转换结束
void vWaveformCompleteFromISR(void)
{
    if (state != SAMPLING) {
        return;
    }

    // DMA2 通道 5 使用普通模式，搬完 1024 个半字即结束一帧。
    // 先切断采样节拍，再停止 ADC3，避免影响仍由 TIM3 驱动的 ADC1。
    if (HAL_TIM_Base_Stop(&htim8) != HAL_OK || HAL_ADC_Stop_DMA(&hadc3) != HAL_OK) {
        Error_Handler();
    }

    // 先读取本帧的实际采样率，再让采集期间修改的档位生效，避免一帧中途改变采样间隔。
    frameSampleRate[completedFrames & 1U] = fWaveformGetSampleRate();
    ++completedFrames;
    vApplySampleRate();
    // 先更新帧号，再通知 LCD 任务读取刚写完的那一行。单次模式也要显示最后一帧。
    vLCDNotifyWaveformFromISR();
    // 采完一帧后读取面板的当前运行模式。单次模式保持波形，自动模式等待下一次触发。
    if (RunModePanel_GetMode() == RUN_MODE_ONE_SHOT) {
        state = FRAME_HELD;
    } else {
        waitForEdge();
    }
}
// 从单次模式切回自动模式，重新开始等待触发。
void vWaveformResumeIfHeld(void)
{
    // 先更新等待起点，避免切换模式时旧的超时回调立即触发。
    taskENTER_CRITICAL();
    lastTriggerTick = xTaskGetTickCount();
    // 只在单次采集已结束时重新开启 EXTI3，不打断正在采集的帧。
    if (state == FRAME_HELD) {
        waitForEdge();
    }
    taskEXIT_CRITICAL();

    // 此处由按键任务调用，使用任务版复位函数，队列满时不阻塞按键扫描。
    xTimerReset(triggerTimer, 0);
}
// 将已经采集完成的波形复制到 samples 数组中。
bool bWaveformCopyLatest(uint16_t samples[WAVEFORM_SAMPLE_COUNT], float *sampleRate)
{
    const uint32_t frame = completedFrames;
    if (frame == 0U || samples == NULL || sampleRate == NULL) {
        return false;
    }

    // 读刚写完的那一行。复制时允许中断，若期间换帧，数据可能已被 DMA 重用。
    uint32_t index = (frame - 1U) & 1U;
    const volatile uint16_t *source = rawData[index];
    *sampleRate = frameSampleRate[index];
    for (uint32_t i = 0; i < WAVEFORM_SAMPLE_COUNT; ++i) {
        samples[i] = source[i];
    }
    //换帧检查，有可能dma已经在写入第三帧，此时读取的数据不可靠
    return frame == completedFrames;
}

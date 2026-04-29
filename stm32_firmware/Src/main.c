/*
 * 智能家居安防系统 - STM32F103 主控
 * 功能: 入侵检测、火灾预警、远程通知
 */

#include "main.h"
#include <string.h>
#include <stdio.h>

/* 私有变量定义 */
ADC_HandleTypeDef hadc1;
UART_HandleTypeDef huart1;

/* FreeRTOS 句柄 */
TaskHandle_t xHCSR501TaskHandle = NULL;
TaskHandle_t xMQ2TaskHandle = NULL;
TaskHandle_t xAlarmTaskHandle = NULL;
TaskHandle_t xCommunicationTaskHandle = NULL;
TaskHandle_t xLEDTaskHandle = NULL;

QueueHandle_t xSensorDataQueue = NULL;
QueueHandle_t xAlarmEventQueue = NULL;

SemaphoreHandle_t xUARTSemaphore = NULL;
SemaphoreHandle_t xADCSemaphore = NULL;
SemaphoreHandle_t xHCSR501Semaphore = NULL;

/* 全局状态变量 */
volatile uint8_t g_systemStatus = 0;
volatile uint8_t g_alarmActive = 0;
volatile uint32_t g_lastHCSR501Trigger = 0;
volatile uint16_t g_lastMQ2Value = 0;

/* 私有函数声明 */
static void MX_NVIC_Init(void);

/* 主函数 */
int main(void)
{
    /* MCU 配置 */
    HAL_Init();
    SystemClock_Config();

    /* 初始化所有外设 */
    MX_GPIO_Init();
    MX_USART1_UART_Init();
    MX_ADC1_Init();
    MX_NVIC_Init();

    /* 创建 FreeRTOS 对象 */
    xSensorDataQueue = xQueueCreate(SENSOR_DATA_QUEUE_SIZE, sizeof(SensorData_t));
    xAlarmEventQueue = xQueueCreate(ALARM_EVENT_QUEUE_SIZE, sizeof(AlarmEvent_t));

    xUARTSemaphore = xSemaphoreCreateMutex();
    xADCSemaphore = xSemaphoreCreateMutex();
    xHCSR501Semaphore = xSemaphoreCreateBinary();

    /* 创建任务 */
    xTaskCreate(vHCSR501Task, "HCSR501", TASK_STACK_SIZE, NULL, TASK_PRIORITY_SENSOR, &xHCSR501TaskHandle);
    xTaskCreate(vMQ2Task, "MQ2", TASK_STACK_SIZE, NULL, TASK_PRIORITY_SENSOR, &xMQ2TaskHandle);
    xTaskCreate(vAlarmTask, "Alarm", TASK_STACK_SIZE, NULL, TASK_PRIORITY_ALARM, &xAlarmTaskHandle);
    xTaskCreate(vCommunicationTask, "Comm", TASK_STACK_SIZE * 2, NULL, TASK_PRIORITY_COMM, &xCommunicationTaskHandle);
    xTaskCreate(vLEDTask, "LED", TASK_STACK_SIZE, NULL, TASK_PRIORITY_LED, &xLEDTaskHandle);

    /* 启动调度器 */
    vTaskStartScheduler();

    /* 如果运行到这里，说明调度器启动失败 */
    while (1)
    {
        Error_Handler();
    }
}

/* 系统时钟配置 */
void SystemClock_Config(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};
    RCC_PeriphCLKInitTypeDef PeriphClkInit = {0};

    /* 初始化 LSE 时钟 */
    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_LSE;
    RCC_OscInitStruct.LSEState = RCC_LSE_ON;
    RCC_OscInitStruct.HSEState = RCC_HSE_ON;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
    RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    RCC_OscInitStruct.PLL.PLLMUL = RCC_PLL_MUL9;

    if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
    {
        Error_Handler();
    }

    /* 初始化 CPU, AHB 和 APB 总线时钟 */
    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                  | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
    RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

    if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
    {
        Error_Handler();
    }

    /* 配置 ADC 时钟 */
    PeriphClkInit.PeriphClockSelection = RCC_PERIPHCLK_ADC;
    PeriphClkInit.AdcClockSelection = RCC_ADCPCLK2_DIV6;
    if (HAL_RCCEx_PeriphCLKConfig(&PeriphClkInit) != HAL_OK)
    {
        Error_Handler();
    }
}

/* NVIC 配置 */
static void MX_NVIC_Init(void)
{
    /* USART1 中断配置 */
    HAL_NVIC_SetPriority(USART1_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);

    /* ADC1 中断配置 */
    HAL_NVIC_SetPriority(ADC1_2_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(ADC1_2_IRQn);

    /* EXTI 线中断配置 (用于 HC-SR501) */
    HAL_NVIC_SetPriority(EXTI0_IRQn, 5, 0);
    HAL_NVIC_EnableIRQ(EXTI0_IRQn);
}

/* GPIO 初始化 */
void MX_GPIO_Init(void)
{
    GPIO_InitTypeDef GPIO_InitStruct = {0};

    /* 使能时钟 */
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOC_CLK_ENABLE();

    /* 配置 HC-SR501 输入引脚 (PA0) - 双边沿中断触发 */
    GPIO_InitStruct.Pin = HC_SR501_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_IT_RISING_FALLING;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(HC_SR501_PORT, &GPIO_InitStruct);

    /* 配置 MQ2 模拟输入引脚 (PA1) */
    GPIO_InitStruct.Pin = MQ2_ANALOG_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
    HAL_GPIO_Init(MQ2_ANALOG_PORT, &GPIO_InitStruct);

    /* 配置状态 LED 引脚 (PC13) */
    GPIO_InitStruct.Pin = LED_STATUS_PIN;
    GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
    HAL_GPIO_Init(LED_STATUS_PORT, &GPIO_InitStruct);

    /* 初始状态 LED 关闭 */
    HAL_GPIO_WritePin(LED_STATUS_PORT, LED_STATUS_PIN, GPIO_PIN_SET);
}

/* USART1 初始化 (用于 ESP8266 通信) */
void MX_USART1_UART_Init(void)
{
    huart1.Instance = USART1;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;

    if (HAL_UART_Init(&huart1) != HAL_OK)
    {
        Error_Handler();
    }
}

/* ADC1 初始化 (用于 MQ-2 烟雾传感器) */
void MX_ADC1_Init(void)
{
    ADC_ChannelConfTypeDef sConfig = {0};

    /* 配置 ADC */
    hadc1.Instance = ADC1;
    hadc1.Init.ScanConvMode = ADC_SCAN_DISABLE;
    hadc1.Init.ContinuousConvMode = DISABLE;
    hadc1.Init.DiscontinuousConvMode = DISABLE;
    hadc1.Init.ExternalTrigConv = ADC_SOFTWARE_START;
    hadc1.Init.DataAlign = ADC_DATAALIGN_RIGHT;
    hadc1.Init.NbrOfConversion = 1;

    if (HAL_ADC_Init(&hadc1) != HAL_OK)
    {
        Error_Handler();
    }

    /* 配置 ADC 通道 */
    sConfig.Channel = ADC_CHANNEL_1;
    sConfig.Rank = ADC_REGULAR_RANK_1;
    sConfig.SamplingTime = ADC_SAMPLETIME_55CYCLES_5;

    if (HAL_ADC_ConfigChannel(&hadc1, &sConfig) != HAL_OK)
    {
        Error_Handler();
    }
}

/* HC-SR501 外部中断回调函数 */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;

    if (GPIO_Pin == HC_SR501_PIN)
    {
        /* 释放信号量，唤醒 HC-SR501 任务 */
        if (xHCSR501Semaphore != NULL)
        {
            xSemaphoreGiveFromISR(xHCSR501Semaphore, &xHigherPriorityTaskWoken);
        }

        /* 如果需要，进行上下文切换 */
        portYIELD_FROM_ISR(xHigherPriorityTaskWoken);
    }
}

/* HC-SR501 人体红外传感器任务 - 中断驱动方式 */
void vHCSR501Task(void *pvParameters)
{
    SensorData_t sensorData;
    AlarmEvent_t alarmEvent;
    uint32_t lastTriggerTime = 0;
    uint32_t lastStateUpdateTime = 0;
    uint8_t currentState;
    uint8_t lastReportedState = 0xFF; /* 初始值，确保首次发送 */

    (void)pvParameters;

    /* 初始读取一次引脚状态 */
    currentState = HAL_GPIO_ReadPin(HC_SR501_PORT, HC_SR501_PIN);
    lastReportedState = currentState;

    /* 发送初始状态 */
    sensorData.type = SENSOR_HC_SR501;
    sensorData.timestamp = xTaskGetTickCount();
    sensorData.value = currentState;
    sensorData.alarmTriggered = 0;
    xQueueSend(xSensorDataQueue, &sensorData, pdMS_TO_TICKS(100));

    for (;;)
    {
        /* 阻塞等待信号量（中断触发），超时时间 2 秒 */
        if (xSemaphoreTake(xHCSR501Semaphore, pdMS_TO_TICKS(2000)) == pdTRUE)
        {
            /* 中断触发，读取当前状态 */
            currentState = HAL_GPIO_ReadPin(HC_SR501_PORT, HC_SR501_PIN);
            uint32_t currentTime = xTaskGetTickCount();

            /* 只有状态变化时才处理 */
            if (currentState != lastReportedState)
            {
                if (currentState == GPIO_PIN_SET)
                {
                    /* 检测到人体移动 - 上升沿 */
                    /* 防抖检查 */
                    if ((currentTime - lastTriggerTime) > pdMS_TO_TICKS(HC_SR501_DEBOUNCE))
                    {
                        lastTriggerTime = currentTime;
                        g_lastHCSR501Trigger = currentTime;

                        /* 准备传感器数据 - 报警状态 */
                        sensorData.type = SENSOR_HC_SR501;
                        sensorData.timestamp = currentTime;
                        sensorData.value = 1;
                        sensorData.alarmTriggered = 1;
                        xQueueSend(xSensorDataQueue, &sensorData, portMAX_DELAY);

                        /* 触发入侵报警事件 */
                        alarmEvent.type = ALARM_INTRUSION;
                        alarmEvent.timestamp = currentTime;
                        snprintf(alarmEvent.message, sizeof(alarmEvent.message),
                                "Intrusion detected at tick %lu", currentTime);
                        xQueueSend(xAlarmEventQueue, &alarmEvent, portMAX_DELAY);
                    }
                }
                else
                {
                    /* 人体离开 - 下降沿 */
                    /* 发送恢复正常状态 */
                    sensorData.type = SENSOR_HC_SR501;
                    sensorData.timestamp = currentTime;
                    sensorData.value = 0;
                    sensorData.alarmTriggered = 0;
                    xQueueSend(xSensorDataQueue, &sensorData, pdMS_TO_TICKS(100));
                }

                lastReportedState = currentState;
                lastStateUpdateTime = currentTime;
            }
        }
        else
        {
            /* 超时，定期发送状态保持（每 10 秒） */
            uint32_t currentTime = xTaskGetTickCount();
            if ((currentTime - lastStateUpdateTime) > pdMS_TO_TICKS(10000))
            {
                /* 读取当前状态并发送 */
                currentState = HAL_GPIO_ReadPin(HC_SR501_PORT, HC_SR501_PIN);

                sensorData.type = SENSOR_HC_SR501;
                sensorData.timestamp = currentTime;
                sensorData.value = currentState;
                sensorData.alarmTriggered = 0;
                xQueueSend(xSensorDataQueue, &sensorData, pdMS_TO_TICKS(100));

                lastStateUpdateTime = currentTime;
            }
        }
    }
}

/* MQ-2 烟雾传感器任务 */
void vMQ2Task(void *pvParameters)
{
    SensorData_t sensorData;
    uint32_t lastAlarmTime = 0;
    const uint32_t alarmCooldown = pdMS_TO_TICKS(5000); /* 5秒冷却 */

    (void)pvParameters;

    for (;;)
    {
        uint16_t adcValue = 0;

        /* 获取 ADC 信号量 */
        if (xSemaphoreTake(xADCSemaphore, pdMS_TO_TICKS(100)) == pdTRUE)
        {
            /* 启动 ADC 转换 */
            HAL_ADC_Start(&hadc1);

            /* 等待转换完成 */
            if (HAL_ADC_PollForConversion(&hadc1, pdMS_TO_TICKS(100)) == HAL_OK)
            {
                adcValue = HAL_ADC_GetValue(&hadc1);
                g_lastMQ2Value = adcValue;
            }

            HAL_ADC_Stop(&hadc1);
            xSemaphoreGive(xADCSemaphore);
        }

        /* 检查烟雾浓度 */
        uint32_t currentTime = xTaskGetTickCount();

        if (adcValue >= MQ2_THRESHOLD)
        {
            /* 烟雾浓度超过阈值 */
            sensorData.type = SENSOR_MQ2;
            sensorData.timestamp = currentTime;
            sensorData.value = adcValue;
            sensorData.alarmTriggered = 1;

            xQueueSend(xSensorDataQueue, &sensorData, pdMS_TO_TICKS(100));

            /* 检查冷却时间 */
            if ((currentTime - lastAlarmTime) > alarmCooldown)
            {
                lastAlarmTime = currentTime;

                /* 触发火灾报警 */
                AlarmEvent_t alarmEvent;
                alarmEvent.type = ALARM_FIRE;
                alarmEvent.timestamp = currentTime;
                snprintf(alarmEvent.message, sizeof(alarmEvent.message), "Fire alarm! Smoke level: %u", adcValue);
                xQueueSend(xAlarmEventQueue, &alarmEvent, pdMS_TO_TICKS(100));
            }
        }
        else
        {
            /* 正常状态，定期发送数据 */
            sensorData.type = SENSOR_MQ2;
            sensorData.timestamp = currentTime;
            sensorData.value = adcValue;
            sensorData.alarmTriggered = 0;
            xQueueSend(xSensorDataQueue, &sensorData, pdMS_TO_TICKS(100));
        }

        /* 采样间隔 1 秒 */
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

/* 报警处理任务 */
void vAlarmTask(void *pvParameters)
{
    AlarmEvent_t alarmEvent;
    static uint8_t currentAlarmState = ALARM_NONE;

    (void)pvParameters;

    for (;;)
    {
        /* 等待报警事件 */
        if (xQueueReceive(xAlarmEventQueue, &alarmEvent, portMAX_DELAY) == pdTRUE)
        {
            /* 更新报警状态 */
            switch (alarmEvent.type)
            {
                case ALARM_INTRUSION:
                    if (currentAlarmState == ALARM_FIRE)
                    {
                        currentAlarmState = ALARM_BOTH;
                    }
                    else
                    {
                        currentAlarmState = ALARM_INTRUSION;
                    }
                    g_alarmActive = 1;
                    break;

                case ALARM_FIRE:
                    if (currentAlarmState == ALARM_INTRUSION)
                    {
                        currentAlarmState = ALARM_BOTH;
                    }
                    else
                    {
                        currentAlarmState = ALARM_FIRE;
                    }
                    g_alarmActive = 1;
                    break;

                default:
                    break;
            }

            /* 记录报警信息 */
            g_systemStatus = currentAlarmState;
        }
    }
}

/* 通信任务 - 与 ESP8266 通信 */
void vCommunicationTask(void *pvParameters)
{
    SensorData_t sensorData;
    AlarmEvent_t alarmEvent;
    char txBuffer[256];
    uint8_t hasAlarmToSend = 0;
    AlarmEvent_t pendingAlarm;

    (void)pvParameters;

    for (;;)
    {
        /* 检查是否有待发送的报警 */
        if (xQueuePeek(xAlarmEventQueue, &alarmEvent, 0) == pdTRUE)
        {
            if (xQueueReceive(xAlarmEventQueue, &alarmEvent, pdMS_TO_TICKS(100)) == pdTRUE)
            {
                pendingAlarm = alarmEvent;
                hasAlarmToSend = 1;
            }
        }

        /* 检查是否有传感器数据 */
        if (xQueueReceive(xSensorDataQueue, &sensorData, pdMS_TO_TICKS(500)) == pdTRUE)
        {
            /* 准备 JSON 格式的数据 */
            if (sensorData.alarmTriggered)
            {
                snprintf(txBuffer, sizeof(txBuffer),
                         "{\"type\":\"alarm\",\"sensor\":\"%s\",\"value\":%u,\"timestamp\":%lu}\r\n",
                         sensorData.type == SENSOR_HC_SR501 ? "HC-SR501" : "MQ-2",
                         sensorData.value,
                         sensorData.timestamp);
            }
            else
            {
                snprintf(txBuffer, sizeof(txBuffer),
                         "{\"type\":\"data\",\"sensor\":\"%s\",\"value\":%u,\"timestamp\":%lu}\r\n",
                         sensorData.type == SENSOR_HC_SR501 ? "HC-SR501" : "MQ-2",
                         sensorData.value,
                         sensorData.timestamp);
            }

            /* 通过 UART 发送到 ESP8266 */
            if (xSemaphoreTake(xUARTSemaphore, pdMS_TO_TICKS(1000)) == pdTRUE)
            {
                HAL_UART_Transmit(&huart1, (uint8_t*)txBuffer, strlen(txBuffer), pdMS_TO_TICKS(1000));
                xSemaphoreGive(xUARTSemaphore);
            }
        }

        /* 发送报警事件 */
        if (hasAlarmToSend)
        {
            const char* alarmTypeStr;
            switch (pendingAlarm.type)
            {
                case ALARM_INTRUSION:
                    alarmTypeStr = "intrusion";
                    break;
                case ALARM_FIRE:
                    alarmTypeStr = "fire";
                    break;
                case ALARM_BOTH:
                    alarmTypeStr = "both";
                    break;
                default:
                    alarmTypeStr = "unknown";
                    break;
            }

            snprintf(txBuffer, sizeof(txBuffer),
                     "{\"type\":\"event\",\"alarm\":\"%s\",\"message\":\"%s\",\"timestamp\":%lu}\r\n",
                     alarmTypeStr,
                     pendingAlarm.message,
                     pendingAlarm.timestamp);

            if (xSemaphoreTake(xUARTSemaphore, pdMS_TO_TICKS(1000)) == pdTRUE)
            {
                HAL_UART_Transmit(&huart1, (uint8_t*)txBuffer, strlen(txBuffer), pdMS_TO_TICKS(1000));
                xSemaphoreGive(xUARTSemaphore);
            }

            hasAlarmToSend = 0;
        }

        /* 定期发送心跳包 */
        static TickType_t lastHeartbeat = 0;
        TickType_t currentTick = xTaskGetTickCount();

        if ((currentTick - lastHeartbeat) > pdMS_TO_TICKS(10000))
        {
            lastHeartbeat = currentTick;
            snprintf(txBuffer, sizeof(txBuffer),
                     "{\"type\":\"heartbeat\",\"status\":%u,\"alarm\":%u}\r\n",
                     g_systemStatus,
                     g_alarmActive);

            if (xSemaphoreTake(xUARTSemaphore, pdMS_TO_TICKS(1000)) == pdTRUE)
            {
                HAL_UART_Transmit(&huart1, (uint8_t*)txBuffer, strlen(txBuffer), pdMS_TO_TICKS(1000));
                xSemaphoreGive(xUARTSemaphore);
            }
        }
    }
}

/* LED 状态指示任务 */
void vLEDTask(void *pvParameters)
{
    (void)pvParameters;

    for (;;)
    {
        if (g_alarmActive)
        {
            /* 报警状态：快速闪烁 */
            HAL_GPIO_TogglePin(LED_STATUS_PORT, LED_STATUS_PIN);
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        else if (g_systemStatus == 0)
        {
            /* 正常状态：慢闪烁 */
            HAL_GPIO_TogglePin(LED_STATUS_PORT, LED_STATUS_PIN);
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
        else
        {
            /* 其他状态：中等闪烁 */
            HAL_GPIO_TogglePin(LED_STATUS_PORT, LED_STATUS_PIN);
            vTaskDelay(pdMS_TO_TICKS(500));
        }
    }
}

/* UART 接收完成回调 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart->Instance == USART1)
    {
        /* 处理从 ESP8266 接收到的数据 */
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        /* 可以在这里添加接收数据的处理逻辑 */
    }
}

/* ADC 转换完成回调 */
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef* hadc)
{
    if (hadc->Instance == ADC1)
    {
        /* ADC 转换完成 */
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        /* 可以在这里添加中断级别的处理 */
    }
}

/* 错误处理 */
void Error_Handler(void)
{
    __disable_irq();
    while (1)
    {
        /* 无限循环，指示错误 */
    }
}

/* FreeRTOS 内存管理 */
void vApplicationMallocFailedHook(void)
{
    /* 内存分配失败 */
    taskDISABLE_INTERRUPTS();
    for (;;);
}

void vApplicationStackOverflowHook(TaskHandle_t pxTask, char *pcTaskName)
{
    (void)pcTaskName;
    (void)pxTask;

    /* 堆栈溢出 */
    taskDISABLE_INTERRUPTS();
    for (;;);
}

void vApplicationIdleHook(void)
{
    /* 空闲钩子，可以在这里进入低功耗模式 */
}

/* 中断服务函数 */
void EXTI0_IRQHandler(void)
{
    HAL_GPIO_EXTI_IRQHandler(HC_SR501_PIN);
}

void USART1_IRQHandler(void)
{
    HAL_UART_IRQHandler(&huart1);
}

void ADC1_2_IRQHandler(void)
{
    HAL_ADC_IRQHandler(&hadc1);
}

#ifdef  USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
    /* 断言失败 */
    while (1)
    {
    }
}
#endif

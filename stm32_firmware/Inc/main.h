/*
 * 智能家居安防系统 - STM32F103 主控
 * 功能: 入侵检测、火灾预警、远程通知
 */

#ifndef __MAIN_H
#define __MAIN_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "stm32f1xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

/* Exported types ------------------------------------------------------------*/
typedef enum {
    SENSOR_HC_SR501,    /* 人体红外传感器 */
    SENSOR_MQ2,          /* 烟雾传感器 */
    SENSOR_COUNT
} SensorType_t;

typedef enum {
    ALARM_NONE = 0,
    ALARM_INTRUSION,     /* 入侵报警 */
    ALARM_FIRE,          /* 火灾报警 */
    ALARM_BOTH           /* 双重报警 */
} AlarmType_t;

typedef struct {
    SensorType_t type;
    uint32_t timestamp;
    uint16_t value;
    uint8_t alarmTriggered;
} SensorData_t;

typedef struct {
    AlarmType_t type;
    uint32_t timestamp;
    char message[64];
} AlarmEvent_t;

/* Exported constants --------------------------------------------------------*/
/* GPIO 引脚定义 */
#define HC_SR501_PIN        GPIO_PIN_0
#define HC_SR501_PORT       GPIOA

#define MQ2_ANALOG_PIN      GPIO_PIN_1
#define MQ2_ANALOG_PORT     GPIOA

#define ESP8266_TX_PIN      GPIO_PIN_9
#define ESP8266_RX_PIN      GPIO_PIN_10
#define ESP8266_USART       USART1

#define LED_STATUS_PIN      GPIO_PIN_13
#define LED_STATUS_PORT     GPIOC

/* 传感器阈值 */
#define MQ2_THRESHOLD       2000    /* 烟雾浓度阈值 */
#define HC_SR501_DEBOUNCE   500     /* 人体检测防抖时间 (ms) */

/* 任务优先级 */
#define TASK_PRIORITY_ALARM     ( tskIDLE_PRIORITY + 4 )
#define TASK_PRIORITY_SENSOR    ( tskIDLE_PRIORITY + 3 )
#define TASK_PRIORITY_COMM      ( tskIDLE_PRIORITY + 2 )
#define TASK_PRIORITY_LED       ( tskIDLE_PRIORITY + 1 )

/* 队列大小 */
#define SENSOR_DATA_QUEUE_SIZE      10
#define ALARM_EVENT_QUEUE_SIZE      5

/* 任务堆栈大小 */
#define TASK_STACK_SIZE          256

/* 通信超时 */
#define COMM_TIMEOUT_MS          5000

/* Exported macro ------------------------------------------------------------*/
/* Exported functions ------------------------------------------------------- */
void SystemClock_Config(void);
void Error_Handler(void);

/* 传感器任务 */
void vHCSR501Task(void *pvParameters);
void vMQ2Task(void *pvParameters);

/* 报警处理任务 */
void vAlarmTask(void *pvParameters);

/* 通信任务 */
void vCommunicationTask(void *pvParameters);

/* LED状态指示任务 */
void vLEDTask(void *pvParameters);

/* 外设初始化 */
void MX_GPIO_Init(void);
void MX_USART1_UART_Init(void);
void MX_ADC1_Init(void);

/* 辅助函数 */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart);
void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *hadc);

#ifdef __cplusplus
}
#endif

#endif /* __MAIN_H */

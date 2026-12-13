#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H
#include "stm32f10x.h"
void App_AssertFailed(const char *file, unsigned long line);
#define configASSERT(x) do { if (!(x)) App_AssertFailed(__FILE__, __LINE__); } while (0)
#define configUSE_PREEMPTION                     1
#define configUSE_TIME_SLICING                   1
#define configCPU_CLOCK_HZ                       (SystemCoreClock)
#define configTICK_RATE_HZ                       1000u
#define configMAX_PRIORITIES                     5u
#define configMINIMAL_STACK_SIZE                 128u
#define configTOTAL_HEAP_SIZE                    (8u * 1024u)
#define configMAX_TASK_NAME_LEN                  16u
#define configUSE_16_BIT_TICKS                    0
#define configIDLE_SHOULD_YIELD                   1
#define configUSE_IDLE_HOOK                      0
#define configUSE_TICK_HOOK                      0
#define configCHECK_FOR_STACK_OVERFLOW           2
#define configUSE_MALLOC_FAILED_HOOK             1
#define configSUPPORT_DYNAMIC_ALLOCATION         1
#define configSUPPORT_STATIC_ALLOCATION          0
#define configUSE_MUTEXES                        1
#define configUSE_RECURSIVE_MUTEXES              0
#define configUSE_COUNTING_SEMAPHORES            0
#define configQUEUE_REGISTRY_SIZE                0
#define configUSE_TIMERS                         0
#define configUSE_CO_ROUTINES                    0
#define configUSE_TRACE_FACILITY                 0
#define configGENERATE_RUN_TIME_STATS            0
#define INCLUDE_vTaskDelay                       1
#define INCLUDE_vTaskDelayUntil                  1
#define INCLUDE_vTaskDelete                      0
#define INCLUDE_vTaskSuspend                     0
#define INCLUDE_uxTaskGetStackHighWaterMark       1
#define configPRIO_BITS                          4u
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY  15u
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5u
/* ARMCC 5 内联汇编会直接引用此宏，常量不能带 C 语言的 u 后缀。 */
#define configKERNEL_INTERRUPT_PRIORITY          0xF0
#define configMAX_SYSCALL_INTERRUPT_PRIORITY      0x50
/* 启动文件的三个异常入口交给 FreeRTOS Cortex-M3 移植层。 */
#define vPortSVCHandler                          SVC_Handler
#define xPortPendSVHandler                       PendSV_Handler
#define xPortSysTickHandler                      SysTick_Handler
#endif

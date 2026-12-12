#ifndef FLASH_STORE_H
#define FLASH_STORE_H
#include "stm32f10x.h"

/* C8T6 的 64 KB Flash 最后 2 KB，链接器必须限制代码区域为前 62 KB。 */
#define STORE_BASE       0x0800F800u
#define STORE_PAGE_SIZE  1024u
#define STORE_PAGE_COUNT 2u

typedef struct {
    uint32_t previous;
    uint32_t current;
} FlashStoreResult;

/* 启动前调用一次：读取上次次数，追加本次次数，回读确认后返回 0。
 * 10=容量信息异常；11=计数溢出；12=擦除失败；13=写入失败；14=回读失败。
 * 不处理选项字节、保护位或其他地址，不从运行任务里并发调用。
 */
uint16_t FlashStore_RecordBoot(FlashStoreResult *result);
#endif

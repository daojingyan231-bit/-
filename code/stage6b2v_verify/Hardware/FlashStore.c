#include "FlashStore.h"

#define RECORD_SIZE 16u
#define SLOTS_PER_PAGE (STORE_PAGE_SIZE / RECORD_SIZE)
#define RECORD_MAGIC 0x53544734u
#define RECORD_COMMIT 0xA55AA55Au

static uint32_t ReadWord(uint32_t address)
{
    return *(volatile const uint32_t *)address;
}

static uint32_t SlotAddress(uint32_t page, uint32_t slot)
{
    return STORE_BASE + page * STORE_PAGE_SIZE + slot * RECORD_SIZE;
}

/* 校验魔数、计数反码和最后提交字，过滤空记录和未写完的记录。 */
static uint8_t Valid(uint32_t address)
{
    uint32_t count = ReadWord(address + 4u);
    return ReadWord(address) == RECORD_MAGIC && count != 0u &&
           ReadWord(address + 8u) == ~count &&
           ReadWord(address + 12u) == RECORD_COMMIT;
}

static uint8_t Empty(uint32_t address)
{
    uint32_t i;
    for (i = 0u; i < RECORD_SIZE; i += 4u) {
        if (ReadWord(address + i) != 0xFFFFFFFFu) { return 0u; }
    }
    return 1u;
}

uint16_t FlashStore_RecordBoot(FlashStoreResult *result)
{
    uint32_t page, slot, address;
    uint32_t latest = 0u, latest_page = 0u, latest_slot = 0u;
    uint32_t target = 0u, words[4], i;
    uint8_t found = 0u;
    uint16_t error = 0u;
    uint16_t capacity = *(volatile const uint16_t *)0x1FFFF7E0u;

    /* 使用器件容量寄存器做最低容量核对；不是精确芯片型号鉴定。 */
    if (result == 0 || capacity < 64u || capacity == 0xFFFFu) { return 10u; }
    for (page = 0u; page < STORE_PAGE_COUNT; ++page) {
        for (slot = 0u; slot < SLOTS_PER_PAGE; ++slot) {
            address = SlotAddress(page, slot);
            if (Valid(address) && ReadWord(address + 4u) > latest) {
                latest = ReadWord(address + 4u);
                latest_page = page;
                latest_slot = slot;
                found = 1u;
            }
        }
    }
    if (latest == 0xFFFFFFFFu) { return 11u; }
    result->previous = latest;
    result->current = latest + 1u;

    /* 在最新记录之后追加。写坏的槽位跳过，不在非空半字上重写。 */
    page = found ? latest_page : 0u;
    slot = found ? latest_slot + 1u : 0u;
    for (; slot < SLOTS_PER_PAGE; ++slot) {
        address = SlotAddress(page, slot);
        if (Empty(address)) { target = address; break; }
    }

    FLASH_Unlock();
    FLASH_ClearFlag(FLASH_FLAG_EOP | FLASH_FLAG_PGERR | FLASH_FLAG_WRPRTERR);
    if (target == 0u) {
        /* 本页满后先擦另一页，最新已提交记录留在原页。
         * 新记录完全提交之前不擦除最新记录所在页。
         */
        page = found ? 1u - latest_page : 0u;
        target = SlotAddress(page, 0u);
        if (FLASH_ErasePage(target) != FLASH_COMPLETE) { error = 12u; }
    }
    if (error == 0u) {
        words[0] = RECORD_MAGIC;
        words[1] = result->current;
        words[2] = ~result->current;
        words[3] = RECORD_COMMIT; /* 最后写提交字，不把半写记录当作有效记录。 */
        for (i = 0u; i < 4u; ++i) {
            if (FLASH_ProgramWord(target + i * 4u, words[i]) != FLASH_COMPLETE) {
                error = 13u;
                break;
            }
        }
    }
    FLASH_Lock();
    if (error != 0u) { return error; }
    if (!Valid(target) || ReadWord(target + 4u) != result->current) { return 14u; }
    return 0u;
}

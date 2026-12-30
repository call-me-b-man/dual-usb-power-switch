#include "update.h"
#include "ch32v20x.h"

/* CH32V20x standard programming: 4 KiB erase / 16-bit write.
 * Keep the flash-busy loop in SRAM; only the loader calls these routines. */
#define APP_BASE (0x08000000U + APP_OFFSET)
#define SECTOR 4096U
#define ERRORS (FLASH_STATR_PGERR | FLASH_STATR_WRPRTERR)
_Static_assert(APP_BASE % SECTOR == 0 && APP_BASE + APP_SLOT_SIZE == 0x08008000U,
               "Application must occupy the last five sectors");

const uint8_t *app_view(void) { return (const uint8_t *)APP_BASE; }

__attribute__((section(".ramfunc"), noinline))
static bool program(uint32_t address, uint16_t value, bool erase)
{
    if (FLASH->STATR & FLASH_STATR_BSY) return false;
    if (FLASH->CTLR & FLASH_CTLR_LOCK) {
        FLASH->KEYR = 0x45670123U;
        FLASH->KEYR = 0xCDEF89ABU;
    }
    if (FLASH->CTLR & FLASH_CTLR_LOCK) return false;
    FLASH->STATR = ERRORS | FLASH_STATR_EOP;
    uint32_t mode = erase ? FLASH_CTLR_PER : FLASH_CTLR_PG;
    FLASH->CTLR |= mode;
    if (erase) {
        FLASH->ADDR = address;
        FLASH->CTLR |= FLASH_CTLR_STRT;
    } else {
        *(volatile uint16_t *)address = value;
    }
    uint32_t budget = 4800000U;
    while ((FLASH->STATR & FLASH_STATR_BSY) && --budget) {}
    FLASH->CTLR &= ~mode;
    FLASH->CTLR |= FLASH_CTLR_LOCK;
    return budget && !(FLASH->STATR & ERRORS);
}

bool app_erase(void)
{
    /* Invalidate the commit marker before touching any application code. */
    for (uint32_t n = APP_SLOT_SIZE; n; n -= SECTOR) {
        uint32_t addr = APP_BASE + n - SECTOR;
        __disable_irq();
        bool ok = program(addr, 0, true);
        __enable_irq();
        if (!ok) return false;
        for (unsigned i = 0; i < SECTOR; i += 4)
            if (*(volatile uint32_t *)(addr + i) != UINT32_MAX) return false;
    }
    return true;
}

bool app_write(uint32_t offset, const uint8_t *data, unsigned size)
{
    if ((offset | size) & 1U || offset >= APP_SLOT_SIZE || size > APP_SLOT_SIZE-offset)
        return false;
    for (unsigned i = 0; i < size; i += 2) {
        uint16_t v = data[i] | (uint16_t)data[i+1] << 8;
        uint32_t addr = APP_BASE + offset + i;
        if (v != UINT16_MAX) {
            __disable_irq();
            bool ok = program(addr, v, false);
            __enable_irq();
            if (!ok) return false;
        }
        if (*(volatile uint16_t *)addr != v) return false;
    }
    return true;
}

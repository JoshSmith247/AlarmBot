#include <stdio.h>
#include <string.h>
#include "hardware/flash.h"
#include "pico/flash.h"
#include "store.h"

#define STORE_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define STORE_MAGIC 0x414C524Du /* "ALRM" */

typedef struct {
    uint32_t magic;
    uint16_t minute;
    uint8_t enabled, check;
} rec_t;

static uint8_t check(const rec_t *r)
{
    return (uint8_t)(r->minute ^ (r->minute >> 8) ^ r->enabled ^ 0x5A);
}

int store_load(uint16_t *minute, uint8_t *enabled)
{
    rec_t r;
    memcpy(&r, (const void *)(XIP_BASE + STORE_OFFSET), sizeof r);
    if (r.magic != STORE_MAGIC || r.check != check(&r) || r.minute >= 24 * 60 || r.enabled > 1)
        return 0;
    *minute = r.minute;
    *enabled = r.enabled;
    return 1;
}

static void write_page(void *page)
{
    flash_range_erase(STORE_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(STORE_OFFSET, page, FLASH_PAGE_SIZE);
}

void store_save(uint16_t minute, uint8_t enabled)
{
    static uint8_t page[FLASH_PAGE_SIZE];
    rec_t r = {STORE_MAGIC, minute, enabled, 0};
    r.check = check(&r);
    memset(page, 0xFF, sizeof page);
    memcpy(page, &r, sizeof r);
    /* Interrupts (including Wi-Fi) pause for the ~50 ms erase. */
    if (flash_safe_execute(write_page, page, 200) != PICO_OK)
        printf("alarm save failed\n");
}

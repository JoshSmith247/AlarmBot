#include <stdio.h>
#include <string.h>
#include "hardware/flash.h"
#include "pico/flash.h"
#include "store.h"

#define STORE_OFFSET (PICO_FLASH_SIZE_BYTES - FLASH_SECTOR_SIZE)
#define STORE_MAGIC 0x32524C41u /* "ALR2"; older records are ignored */

typedef struct {
    uint32_t magic;
    store_t s;
    uint8_t check;
} rec_t;

static uint8_t check(const store_t *s)
{
    const uint8_t *b = (const uint8_t *)s;
    uint8_t c = 0x5A;
    for (size_t i = 0; i < sizeof *s; i++)
        c = (uint8_t)(c * 31 + b[i]);
    return c;
}

int store_load(store_t *s)
{
    rec_t r;
    memcpy(&r, (const void *)(XIP_BASE + STORE_OFFSET), sizeof r);
    if (r.magic != STORE_MAGIC || r.check != check(&r.s) || r.s.minute >= 24 * 60 || r.s.enabled > 1 ||
        r.s.speed < 10 || r.s.speed > 100 || r.s.snooze_min < 1 || r.s.snooze_min > 30)
        return 0;
    *s = r.s;
    return 1;
}

static void write_page(void *page)
{
    flash_range_erase(STORE_OFFSET, FLASH_SECTOR_SIZE);
    flash_range_program(STORE_OFFSET, page, FLASH_PAGE_SIZE);
}

void store_save(const store_t *s)
{
#ifdef WOKWI
    /* Erasing flash stalls the Wokwi simulation, so the simulator build only reports it.
     * Saving is checked on hardware: change the alarm, power-cycle, look for "saved alarm". */
    printf("alarm save skipped in simulator\n");
    (void)s;
    return;
#endif
    static uint8_t page[FLASH_PAGE_SIZE];
    rec_t r;
    memset(&r, 0, sizeof r);
    r.magic = STORE_MAGIC;
    r.s = *s;
    r.check = check(s);
    memset(page, 0xFF, sizeof page);
    memcpy(page, &r, sizeof r);
    /* Interrupts (including Wi-Fi) pause for the ~50 ms erase. */
    if (flash_safe_execute(write_page, page, 200) != PICO_OK)
        printf("alarm save failed\n");
}

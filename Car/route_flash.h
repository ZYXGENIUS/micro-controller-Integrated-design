/* F103C8: last 40 KiB reserved in the Keil linker settings.
   Alternate 20-page slots. Write the commit marker last. */
#define SLOT_A 0x08006000U
#define SLOT_B 0x0800B000U
#define COMMIT 0x51A7U

#define LOG_MAGIC 0x32545243U
#define LOG_LIMIT 1135U
static uint32_t log_base;
static unsigned log_count;
static int log_failed;

static uint32_t sequence(uint32_t addr)
{
    const volatile uint32_t *h = (const volatile uint32_t *)addr;
    if (h[0] == LOG_MAGIC && h[1] == ~h[2] &&
        *(volatile uint16_t *)(addr + 12U) == COMMIT) return h[1];
    if (h[0] == 0x31545243U && *(volatile uint16_t *)(addr + 8216U) == COMMIT)
        return h[8212U / 4U];
    return 0;
}

static int flash_done(void)
{
    while (FLASH->SR & FLASH_SR_BSY) {}
    return !(FLASH->SR & (FLASH_SR_PGERR | FLASH_SR_WRPRTERR));
}

static int put_half(uint32_t addr, uint16_t value)
{
    volatile uint16_t *p = (volatile uint16_t *)addr;
    if (value != 0xFFFFU) *p = value;
    return flash_done() && *p == value;
}

static int unlock_log(void)
{
    FLASH->KEYR = 0x45670123U;
    FLASH->KEYR = 0xCDEF89ABU;
    if (FLASH->CR & FLASH_CR_LOCK) return 0;
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_PGERR | FLASH_SR_WRPRTERR;
    return 1;
}

static int write_bytes(uint32_t addr, const void *data, unsigned size)
{
    const uint8_t *p = data;
    unsigned i;
    for (i = 0; i < size; i += 2)
        if (!put_half(addr + i, p[i] | (p[i+1] << 8))) return 0;
    return 1;
}

static int begin_log(void)
{
    uint32_t a = sequence(SLOT_A), b = sequence(SLOT_B);
    uint32_t h[3];
    unsigned i;
    int ok = 0;
    log_base = a > b ? SLOT_B : SLOT_A;
    /* On upgrade, start in the lower slot and continue old numbering. */
    if (!a && !b) {
        a = sequence(0x0800B800U);
        b = sequence(0x0800DC00U);
    }
    h[0] = LOG_MAGIC;
    h[1] = (a > b ? a : b) + 1U;
    h[2] = ~h[1];
    if (!unlock_log()) return 0;
    for (i = 0; i < 20; ++i) {
        FLASH->CR = FLASH_CR_PER;
        FLASH->AR = log_base + i * 1024U;
        FLASH->CR |= FLASH_CR_STRT;
        if (!flash_done()) goto done;
    }
    FLASH->CR = FLASH_CR_PG;
    ok = write_bytes(log_base, h, sizeof(h)) && put_half(log_base + 12U, COMMIT);
done:
    FLASH->CR = FLASH_CR_LOCK;
    return ok;
}

/* Header bytes 16..27 hold the stop reason. Only FINISHED validates it.
   Each 16-byte sample is verified before its separate halfword commit. */
static void append_log(const Record *r, const char *result)
{
    uint32_t addr = log_base + 36U + 18U * log_count;
    if (log_count >= LOG_LIMIT) log_failed = 1;
    if (log_failed) return;
    if (!unlock_log()) {
        log_failed = 1;
        return;
    }
    FLASH->CR = FLASH_CR_PG;
    if ((result && !write_bytes(log_base + 16U, result, 12U)) ||
        !write_bytes(addr, r, sizeof(*r)) || !put_half(addr + 16U, COMMIT))
        log_failed = 1;
    else ++log_count;
    FLASH->CR = FLASH_CR_LOCK;
}


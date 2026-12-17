#include "bullhead-selector.h"
#include <string.h>

/* The SDHCI DMA and cache maintenance use an isolated, aligned page. */
#define BOOT_PAGE_SIZE 4096u
#define BOOT_PAGE_ALIGN __attribute__((aligned(128)))

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static int all_zero(const uint8_t *p, size_t n) {
    size_t i; for (i = 0; i < n; ++i) if (p[i]) return 0; return 1;
}
static int range_ok(uint32_t start, uint32_t length, uint32_t low, uint32_t high) {
    if (!length || (start & 4095u) || (length & 4095u)) return 0;
    if (start < low || start > UINT32_MAX - length) return 0;
    return start + length <= high;
}
static int valid_v0_header(const uint8_t *h, uint32_t length) {
    uint32_t page, sizes[3], cursor;
    unsigned i;

    if (length < BOOT_PAGE_SIZE || memcmp(h, "ANDROID!", 8) != 0) return 0;
    sizes[0] = le32(h + 8); sizes[1] = le32(h + 16); sizes[2] = le32(h + 24);
    page = le32(h + 36);
    if (sizes[0] == 0 || page != BOOT_PAGE_SIZE || le32(h + 40) != 0) return 0;
    cursor = page;
    for (i = 0; i < 3; ++i) {
        uint32_t aligned;
        if (sizes[i] > UINT32_MAX - (page - 1u)) return 0;
        aligned = (sizes[i] + page - 1u) & ~(page - 1u);
        if (aligned > length - cursor) return 0;
        cursor += aligned;
    }
    return 1;
}
static int descriptor(const struct readonly_source *s, uint32_t *length, uint32_t *crc) {
    uint8_t page[DESCRIPTOR_BYTES] BOOT_PAGE_ALIGN; uint32_t off, len;
    if (s->read(s->ctx, DESCRIPTOR_START, page, sizeof page) != 0) return 0;
    if (memcmp(page, DESC_MAGIC, 8) != 0 || le32(page + 8) != DESC_VERSION ||
        !all_zero(page + 24, sizeof page - 24)) return 0;
    off = le32(page + 12); len = le32(page + 16);
    if (!range_ok(off, len, LINUX_START, LINUX_END)) return 0;
    if (off != LINUX_START) return 0;
    *length = len; *crc = le32(page + 20);
    return 1;
}
static uint32_t crc_update(uint32_t crc, const uint8_t *p, size_t n) {
    /* Each entry advances the reflected CRC-32 polynomial 0xedb88320 by four bits. */
    static const uint32_t nibble[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
        0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu,
    };

    for (size_t i = 0; i < n; ++i) {
        crc ^= p[i];
        crc = (crc >> 4) ^ nibble[crc & 0x0fu];
        crc = (crc >> 4) ^ nibble[crc & 0x0fu];
    }
    return crc;
}
uint32_t selector_crc32(const void *data, size_t length)
{
    return crc_update(0xffffffffu, data, length) ^ 0xffffffffu;
}

struct boot_result select_boot(const struct readonly_source *s, int linux_key_pressed,
                               void *scratch, size_t capacity) {
    struct boot_result r = { DUALBOOT_UNBOOTABLE, REASON_ANDROID_REJECTED, 0, 0, NULL };
    uint8_t android_header[BOOT_PAGE_SIZE] BOOT_PAGE_ALIGN;
    uint32_t len, crc;

    if (!s || !s->read) return r;
    if (linux_key_pressed) {
        if (!descriptor(s, &len, &crc) || !scratch || len > capacity ||
            (uintptr_t)scratch % BOOT_PAGE_SIZE || (uintptr_t)scratch > UINTPTR_MAX - len) {
            r.reason = REASON_BAD_DESCRIPTOR;
        } else if (s->read(s->ctx, LINUX_START, scratch, len) != 0) {
            r.reason = REASON_LINUX_IO_ERROR;
        } else if (selector_crc32(scratch, len) != crc) {
            r.reason = REASON_LINUX_CRC_ERROR;
        } else if (!valid_v0_header(scratch, len)) {
            r.reason = REASON_LINUX_HEADER_ERROR;
        } else {
            r.choice = DUALBOOT_LINUX;
            r.reason = REASON_LINUX_REQUESTED;
            r.offset = LINUX_START;
            r.length = len;
            r.loaded = scratch;
            return r;
        }
    } else {
        r.reason = REASON_ANDROID_DEFAULT;
    }
    if (s->read(s->ctx, ANDROID_START, android_header, sizeof android_header) == 0 &&
        valid_v0_header(android_header, ANDROID_END - ANDROID_START)) {
        r.choice = DUALBOOT_ANDROID; r.offset = ANDROID_START;
        r.length = ANDROID_END - ANDROID_START; return r;
    }
    r.choice = DUALBOOT_UNBOOTABLE; r.reason = REASON_ANDROID_REJECTED;
    return r;
}

int boot_region_read(void *ctx, uint32_t offset, void *buffer, size_t length)
{
    const struct boot_region *region = ctx;

    if (region->size != BOOT_BYTES || !region->base ||
        region->base > UINT64_MAX - region->size || !region->block_size ||
        BOOT_PAGE_SIZE % region->block_size || region->base % region->block_size ||
        offset < ANDROID_START || offset >= region->size ||
        length > region->size - offset || offset % region->block_size ||
        length % region->block_size || !buffer || !length)
        return -1;

    return region->read(region->ctx, region->base + offset, buffer, length);
}

int boot_image_read(struct boot_region *region, const struct boot_result *image,
                    uint32_t offset, void *buffer, size_t length)
{
    if (offset > image->length || length > image->length - offset ||
        image->offset > UINT32_MAX - offset)
        return -1;

    return boot_region_read(region, image->offset + offset, buffer, length);
}

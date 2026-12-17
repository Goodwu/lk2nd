#ifndef BULLHEAD_SELECTOR_H
#define BULLHEAD_SELECTOR_H
#include <stddef.h>
#include <stdint.h>

#define BOOT_BYTES       0x02000000u
#define ANDROID_START    0x00080000u
#define LINUX_START      0x00DDA000u
#define DESCRIPTOR_START 0x01FFF000u
#define DESCRIPTOR_BYTES 0x00001000u
#define ANDROID_END      LINUX_START
#define LINUX_END        DESCRIPTOR_START
#define DESC_MAGIC "N5XDBT0\0"
#define DESC_VERSION 0u

typedef int (*readonly_read_fn)(void *ctx, uint32_t physical_offset,
                                void *buffer, size_t length);
struct readonly_source { readonly_read_fn read; void *ctx; };
enum boot_choice { DUALBOOT_UNBOOTABLE = -1, DUALBOOT_ANDROID = 0, DUALBOOT_LINUX = 1 };
enum boot_reason {
    REASON_ANDROID_DEFAULT,
    REASON_LINUX_REQUESTED,
    REASON_BAD_DESCRIPTOR,
    REASON_ANDROID_REJECTED,
    REASON_LINUX_IO_ERROR,
    REASON_LINUX_CRC_ERROR,
    REASON_LINUX_HEADER_ERROR
};
struct boot_result {
    enum boot_choice choice;
    enum boot_reason reason;
    uint32_t offset;
    uint32_t length;
    const void *loaded;
};

/* All reads are abstract and read-only. A failed Linux candidate falls back to Android. */
struct boot_result select_boot(const struct readonly_source *source,
                               int linux_key_pressed, void *scratch, size_t capacity);
/* The base is the original boot GPT entry, before any virtual split. */
typedef int (*boot_disk_read_fn)(void *ctx, uint64_t address, void *buffer,
                                 size_t length);
struct boot_region {
    uint64_t base;
    uint64_t size;
    uint32_t block_size;
    boot_disk_read_fn read;
    void *ctx;
};
int boot_region_read(void *ctx, uint32_t offset, void *buffer, size_t length);
int boot_image_read(struct boot_region *region, const struct boot_result *image,
                    uint32_t offset, void *buffer, size_t length);

uint32_t selector_crc32(const void *data, size_t length);
#endif

#ifndef AEGIS64_KERNEL_MULTIBOOT2_H
#define AEGIS64_KERNEL_MULTIBOOT2_H

#define MULTIBOOT2_BOOTLOADER_MAGIC 0x36D76289U

#define MULTIBOOT_TAG_TYPE_END             0
#define MULTIBOOT_TAG_TYPE_CMDLINE         1
#define MULTIBOOT_TAG_TYPE_BOOT_LOADER_NAME 2
#define MULTIBOOT_TAG_TYPE_MMAP            6
#define MULTIBOOT_TAG_TYPE_FRAMEBUFFER     8
#define MULTIBOOT_TAG_TYPE_MODULE          3
#define MULTIBOOT_TAG_TYPE_ACPI_OLD        14
#define MULTIBOOT_TAG_TYPE_ACPI_NEW        15

#define MULTIBOOT_MEMORY_AVAILABLE         1
#define MULTIBOOT_MEMORY_RESERVED          2
#define MULTIBOOT_MEMORY_ACPI_RECLAIMABLE  3
#define MULTIBOOT_MEMORY_NVS               4
#define MULTIBOOT_MEMORY_BADRAM            5

#include <kernel/types.h>

struct multiboot_tag {
    uint32_t type;
    uint32_t size;
};

struct multiboot_info_header {
    uint32_t total_size;
    uint32_t reserved;
};

struct multiboot_tag_mmap {
    uint32_t type;
    uint32_t size;
    uint32_t entry_size;
    uint32_t entry_version;
};

struct multiboot_mmap_entry {
    uint64_t addr;
    uint64_t len;
    uint32_t type;
    uint32_t zero;
};

struct multiboot_tag_module {
    uint32_t type;
    uint32_t size;
    uint32_t mod_start;
    uint32_t mod_end;
    char cmdline[];
};

struct multiboot_tag_framebuffer {
    uint32_t type;
    uint32_t size;
    uint64_t addr;
    uint32_t pitch;
    uint32_t width;
    uint32_t height;
    uint8_t bpp;
    uint8_t framebuffer_type;
    uint8_t reserved;
} __attribute__((packed));

const struct multiboot_tag *multiboot_find_tag(uintptr_t mb_addr, uint32_t type);
void multiboot_dump_tags(uintptr_t mb_addr);

#endif

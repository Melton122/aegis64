#include <kernel/multiboot2.h>
#include <kernel/printk.h>

static uintptr_t tag_next(uintptr_t cursor)
{
    const struct multiboot_tag *tag = (const void *)cursor;
    return cursor + ((tag->size + 7) & ~7ULL);
}

const struct multiboot_tag *multiboot_find_tag(uintptr_t mb_addr, uint32_t type)
{
    const struct multiboot_info_header *info = (const void *)mb_addr;
    uintptr_t cursor = mb_addr + sizeof(*info);
    uintptr_t end = mb_addr + info->total_size;

    while (cursor < end) {
        const struct multiboot_tag *tag = (const void *)cursor;
        if (tag->type == MULTIBOOT_TAG_TYPE_END)
            break;
        if (tag->type == type)
            return tag;
        cursor = tag_next(cursor);
    }

    return NULL;
}

void multiboot_dump_tags(uintptr_t mb_addr)
{
    const struct multiboot_info_header *info = (const void *)mb_addr;
    uintptr_t cursor = mb_addr + sizeof(*info);
    uintptr_t end = mb_addr + info->total_size;

    printk("multiboot: info=%p size=%u\n", (void *)mb_addr, info->total_size);

    while (cursor < end) {
        const struct multiboot_tag *tag = (const void *)cursor;
        if (tag->type == MULTIBOOT_TAG_TYPE_END)
            break;

        printk("multiboot: tag type=%u size=%u\n", tag->type, tag->size);
        cursor = tag_next(cursor);
    }
}

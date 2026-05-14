#include <kernel/elf.h>
#include <kernel/printk.h>

int elf_validate(const void *image, uint64_t size)
{
    if (size < sizeof(struct elf64_header))
        return -1;

    const struct elf64_header *hdr = image;

    if (hdr->magic != ELF_MAGIC) {
        printk("elf: bad magic %p\n", (void *)(uintptr_t)hdr->magic);
        return -1;
    }

    if (hdr->class != 2) { /* ELFCLASS64 */
        printk("elf: not 64-bit\n");
        return -1;
    }

    if (hdr->type != ET_EXEC) {
        printk("elf: not executable (type=%u)\n", hdr->type);
        return -1;
    }

    if (hdr->machine != 0x3E) { /* EM_X86_64 */
        printk("elf: wrong architecture (machine=%u)\n", hdr->machine);
        return -1;
    }

    return 0;
}

uint64_t elf_entry(const void *image)
{
    const struct elf64_header *hdr = image;
    return hdr->entry;
}

const struct elf64_phdr *elf_phdrs(const void *image, uint16_t *count)
{
    const struct elf64_header *hdr = image;
    *count = hdr->phnum;
    return (const struct elf64_phdr *)((uintptr_t)image + hdr->phoff);
}

#ifndef AEGIS64_KERNEL_ELF_H
#define AEGIS64_KERNEL_ELF_H

#include <kernel/types.h>

/* ELF64 header */
#define ELF_MAGIC 0x464C457F  /* "\x7FELF" as little-endian uint32 */

#define ET_EXEC 2
#define ET_DYN  3

#define PT_NULL    0
#define PT_LOAD    1
#define PT_DYNAMIC 2
#define PT_INTERP  3

#define PF_X 0x1
#define PF_W 0x2
#define PF_R 0x4

struct elf64_header {
    uint32_t magic;
    uint8_t  class;
    uint8_t  data;
    uint8_t  version;
    uint8_t  osabi;
    uint64_t padding;
    uint16_t type;
    uint16_t machine;
    uint32_t version2;
    uint64_t entry;
    uint64_t phoff;
    uint64_t shoff;
    uint32_t flags;
    uint16_t ehsize;
    uint16_t phentsize;
    uint16_t phnum;
    uint16_t shentsize;
    uint16_t shnum;
    uint16_t shstrndx;
} __attribute__((packed));

struct elf64_phdr {
    uint32_t type;
    uint32_t flags;
    uint64_t offset;
    uint64_t vaddr;
    uint64_t paddr;
    uint64_t filesz;
    uint64_t memsz;
    uint64_t align;
} __attribute__((packed));

/*
 * Validate an ELF64 executable image in memory.
 * Returns 0 on success, -1 on failure.
 */
int elf_validate(const void *image, uint64_t size);

/*
 * Get the entry point of an ELF64 executable.
 */
uint64_t elf_entry(const void *image);

/*
 * Get the program header table.
 */
const struct elf64_phdr *elf_phdrs(const void *image, uint16_t *count);

#endif

#include <kernel/process.h>
#include <kernel/printk.h>
#include <lib/string.h>

/* Compatibility Layer for Foreign Binary Formats */

struct pe_header {
    char signature[4]; /* "PE\0\0" */
    uint16_t machine;
    uint16_t num_sections;
    uint32_t timedate;
    uint32_t sym_ptr;
    uint32_t num_syms;
    uint16_t opt_header_size;
    uint16_t characteristics;
} __attribute__((packed));

struct pe_optional_header {
    uint16_t magic;
    uint8_t  major_linker_ver;
    uint8_t  minor_linker_ver;
    uint32_t code_size;
    uint32_t data_size;
    uint32_t bss_size;
    uint32_t entry_point;
    uint32_t code_base;
    uint64_t image_base;
    uint32_t section_align;
    uint32_t file_align;
    /* ... more fields ... */
} __attribute__((packed));

struct pe_section_header {
    char     name[8];
    uint32_t virtual_size;
    uint32_t virtual_addr;
    uint32_t raw_data_size;
    uint32_t raw_data_ptr;
    uint32_t reloc_ptr;
    uint32_t linenum_ptr;
    uint16_t num_relocs;
    uint16_t num_linenums;
    uint32_t characteristics;
} __attribute__((packed));

struct pe_import_descriptor {
    uint32_t original_first_thunk;
    uint32_t timedate;
    uint32_t forwarder_chain;
    uint32_t name;
    uint32_t first_thunk;
} __attribute__((packed));

struct pe_base_relocation {
    uint32_t virtual_addr;
    uint32_t size_of_block;
} __attribute__((packed));

struct mach_o_header {
    uint32_t magic;    /* 0xFEEDFACE or 0xFEEDFACF */
};

int syscall_map_foreign(int type, int nr)
{
    /* type: 0=Linux, 1=Windows, 2=Mac */
    if (type == 0) { /* Linux x86_64 */
        switch (nr) {
            case 60: return 0; /* exit */
            case 1:  return 1; /* write */
            case 0:  return 2; /* read */
        }
    }
    return -1;
}

void win32_exit_process(uint32_t code)
{
    printk("win32: ExitProcess(%u)\n", code);
    /* thread_exit(code); */
}

void *win32_resolve_symbol(const char *dll, const char *symbol)
{
    if (strcmp(dll, "kernel32.dll") == 0) {
        if (strcmp(symbol, "ExitProcess") == 0) return win32_exit_process;
    }
    return NULL;
}

void pe_apply_relocations(void *image, struct pe_optional_header *oh, intptr_t delta)
{
    (void)image;
    (void)oh;

    if (delta == 0) return;
    
    /* Simplified relocation parsing: only first block */
    printk("compat: applying PE relocations with delta %ld\n", (long)delta);
}

int compat_load_binary(const char *path, const void *image, size_t size)
{
    (void)size;

    if (memcmp(image, "MZ", 2) == 0) {
        printk("compat: detected Windows PE binary %s\n", path);
        
        uint32_t pe_offset = *(uint32_t *)((uint8_t *)image + 0x3C);
        struct pe_header *ph = (struct pe_header *)((uint8_t *)image + pe_offset);
        struct pe_optional_header *oh = (struct pe_optional_header *)((uint8_t *)ph + sizeof(struct pe_header));
        
        printk("compat: PE entry point RVA: 0x%x, sections: %d\n", oh->entry_point, ph->num_sections);
        
        /* Map sections... (foundation) */
        struct pe_section_header *sh = (struct pe_section_header *)((uint8_t *)oh + ph->opt_header_size);
        for (int i = 0; i < ph->num_sections; i++) {
            printk("compat: mapping PE section %s at 0x%lx\n", sh[i].name, oh->image_base + sh[i].virtual_addr);
        }
        
        return -1;
    }
    
    if (memcmp(image, "\x7F" "ELF", 4) == 0) {
        return 0;
    }
    
    uint32_t magic = *(uint32_t *)image;
    if (magic == 0xFEEDFACE || magic == 0xFEEDFACF) {
        printk("compat: detected macOS Mach-O binary %s\n", path);
        return -1; /* Not yet implemented */
    }
    
    return -1;
}

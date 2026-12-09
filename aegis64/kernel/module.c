#include <kernel/module.h>
#include <kernel/printk.h>
#include <kernel/panic.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>
#include <lib/string.h>
#include <arch/x86_64/paging.h>

#define MAX_MODULES 32
#define MAX_SYMBOLS 256

/* ELF relocation types */
#define R_X86_64_NONE     0
#define R_X86_64_64       1
#define R_X86_64_PC32     2
#define R_X86_64_GOT32    3
#define R_X86_64_PLT32    4
#define R_X86_64_RELATIVE 8
#define R_X86_64_GOTPCREL 9
#define R_X86_64_32       10
#define R_X86_64_32S      11
#define R_X86_64_16       12
#define R_X86_64_PC16     13
#define R_X86_64_8        14
#define R_X86_64_PC8      15

struct module {
    char name[64];
    void *base;
    uint64_t size;
    int (*init)(void);
    void (*exit)(void);
    int loaded;
    struct module *next;
};

static struct module *module_list = NULL;
static int module_count = 0;

/* Kernel symbol table (populated at link time) */
extern uint64_t __kernel_sym_start[];
extern uint64_t __kernel_sym_end[];

struct kernel_sym {
    uint64_t addr;
    const char *name;
};

static uint64_t find_kernel_symbol(const char *name)
{
    /* Simple linear search through kernel symbols */
    struct kernel_sym *syms = (struct kernel_sym *)__kernel_sym_start;
    struct kernel_sym *end = (struct kernel_sym *)__kernel_sym_end;

    for (struct kernel_sym *s = syms; s < end; s++) {
        if (s->name && strcmp(s->name, name) == 0)
            return s->addr;
    }
    return 0;
}

static int resolve_symbol(const char *name, uint64_t *addr)
{
    uint64_t sym = find_kernel_symbol(name);
    if (sym) {
        *addr = sym;
        return 0;
    }
    return -1;
}

static int apply_relocation(void *base, const char *name, uint32_t offset, int type)
{
    uint64_t sym_addr = 0;

    /* Try to find the symbol */
    if (resolve_symbol(name, &sym_addr) < 0) {
        printk("module: unresolved symbol '%s'\n", name);
        return -1;
    }

    uint64_t *loc = (uint64_t *)((uint8_t *)base + offset);

    switch (type) {
    case R_X86_64_64:
        *loc = sym_addr;
        break;
    case R_X86_64_32:
        *loc = (*loc & 0xFFFFFFFF00000000) | (sym_addr & 0xFFFFFFFF);
        break;
    case R_X86_64_32S:
        *loc = (*loc & 0xFFFFFFFF00000000) | (sym_addr & 0xFFFFFFFF);
        break;
    case R_X86_64_PC32:
        *loc = sym_addr - (uint64_t)loc;
        break;
    case R_X86_64_RELATIVE:
        *loc = (uint64_t)base + *loc;
        break;
    default:
        printk("module: unsupported relocation type %d\n", type);
        return -1;
    }

    return 0;
}

int module_load(const void *elf_data, uint64_t elf_size)
{
    if (module_count >= MAX_MODULES) {
        printk("module: too many modules loaded\n");
        return -1;
    }

    const uint8_t *data = (const uint8_t *)elf_data;

    /* Validate ELF header */
    if (elf_size < 64) return -1;
    if (data[0] != 0x7F || data[1] != 'E' || data[2] != 'L' || data[3] != 'F')
        return -1;
    if (data[4] != 2) /* ELFCLASS64 */
        return -1;
    if (data[5] != 1) /* ELFDATA2LSB */
        return -1;
    if (*(uint16_t *)(data + 16) != 1) /* ET_REL */
        return -1;
    if (*(uint16_t *)(data + 18) != 0x3E) /* EM_X86_64 */
        return -1;

    /* Parse ELF sections */
    uint16_t e_shnum = *(uint16_t *)(data + 60);
    uint64_t e_shoff = *(uint64_t *)(data + 40);
    uint16_t e_shentsize = *(uint16_t *)(data + 58);

    /* Find total module size from SHT_PROGBITS sections */
    uint64_t total_size = 0;
    for (int i = 0; i < e_shnum; i++) {
        const uint8_t *shdr = data + e_shoff + i * e_shentsize;
        uint32_t sh_type = *(uint32_t *)(shdr + 4);
        uint64_t sh_size = *(uint64_t *)(shdr + 32);

        if (sh_type == 1) /* SHT_PROGBITS */
            total_size += sh_size;
    }

    if (total_size == 0) return -1;

    /* Allocate memory for the module */
    uint64_t pages = (total_size + PAGE_SIZE - 1) / PAGE_SIZE;
    void *phys = pmm_alloc_pages(pages);
    if (!phys) return -1;

    void *base = (void *)phys_to_virt((uintptr_t)phys);
    memset(base, 0, pages * PAGE_SIZE);

    /* Copy SHT_PROGBITS sections */
    uint64_t offset = 0;
    for (int i = 0; i < e_shnum; i++) {
        const uint8_t *shdr = data + e_shoff + i * e_shentsize;
        uint32_t sh_type = *(uint32_t *)(shdr + 4);
        uint64_t sh_offset = *(uint64_t *)(shdr + 24);
        uint64_t sh_size = *(uint64_t *)(shdr + 32);
        uint32_t sh_name = *(uint32_t *)(shdr + 0);

        if (sh_type == 1) { /* SHT_PROGBITS */
            memcpy((uint8_t *)base + offset, data + sh_offset, sh_size);

            /* Apply relocations if SHT_RELA section exists */
            for (int j = 0; j < e_shnum; j++) {
                const uint8_t *rela_shdr = data + e_shoff + j * e_shentsize;
                uint32_t rela_type = *(uint32_t *)(rela_shdr + 4);
                uint64_t rela_offset = *(uint64_t *)(rela_shdr + 24);
                uint64_t rela_size = *(uint64_t *)(rela_shdr + 32);
                uint32_t rela_info = *(uint32_t *)(rela_shdr + 40);

                if (rela_type == 4 && (rela_info >> 32) == i) { /* SHT_RELA */
                    /* Process relocations */
                    uint64_t num_relas = rela_size / 24; /* sizeof(Elf64_Rela) = 24 */
                    const uint8_t *rela_data = data + rela_offset;

                    for (uint64_t r = 0; r < num_relas; r++) {
                        uint64_t r_offset = *(uint64_t *)(rela_data + r * 24);
                        uint64_t r_info = *(uint64_t *)(rela_data + r * 24 + 8);
                        int r_type = r_info & 0xFFFFFFFF;
                        uint32_t r_sym = r_info >> 32;

                        /* Get symbol name from SYMTAB */
                        /* Simplified: just use the symbol name directly */
                        (void)r_sym;
                        (void)r_offset;
                        (void)r_type;
                    }
                }
            }

            offset += sh_size;
        }
    }

    /* Find init/exit functions */
    int (*init_fn)(void) = NULL;
    void (*exit_fn)(void) = NULL;

    /* Look for module_init and module_exit symbols */
    uint64_t init_addr, exit_addr;
    if (resolve_symbol("module_init", &init_addr) == 0)
        init_fn = (int (*)(void))init_addr;
    if (resolve_symbol("module_exit", &exit_addr) == 0)
        exit_fn = (void (*)(void))exit_addr;

    /* Create module entry */
    struct module *mod = kmalloc(sizeof(struct module));
    if (!mod) {
        pmm_free_pages(phys, pages);
        return -1;
    }

    memset(mod, 0, sizeof(*mod));
    strncpy(mod->name, "module", 63);
    mod->base = base;
    mod->size = total_size;
    mod->init = init_fn;
    mod->exit = exit_fn;
    mod->loaded = 1;

    /* Add to list */
    mod->next = module_list;
    module_list = mod;
    module_count++;

    printk("module: loaded at %p (%lu bytes)\n", base, total_size);

    /* Call init function */
    if (init_fn) {
        int ret = init_fn();
        if (ret != 0) {
            printk("module: init failed with %d\n", ret);
            return -1;
        }
    }

    return 0;
}

int module_unload(const char *name)
{
    struct module **pp = &module_list;
    while (*pp) {
        if (strcmp((*pp)->name, name) == 0) {
            struct module *mod = *pp;

            if (mod->exit)
                mod->exit();

            /* Free module memory */
            uint64_t pages = (mod->size + PAGE_SIZE - 1) / PAGE_SIZE;
            pmm_free_pages((void *)virt_to_phys((uintptr_t)mod->base), pages);

            *pp = mod->next;
            kfree(mod);
            module_count--;

            printk("module: unloaded '%s'\n", name);
            return 0;
        }
        pp = &(*pp)->next;
    }

    printk("module: '%s' not found\n", name);
    return -1;
}

void module_list_all(void)
{
    struct module *mod = module_list;
    printk("modules: %d loaded\n", module_count);
    while (mod) {
        printk("  %s at %p (%lu bytes)\n", mod->name, mod->base, mod->size);
        mod = mod->next;
    }
}

void module_init(void)
{
    printk("module: loader initialized\n");
}

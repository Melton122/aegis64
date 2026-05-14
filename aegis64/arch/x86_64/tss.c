#include <arch/x86_64/idt.h>
#include <arch/x86_64/tss.h>
#include <kernel/layout.h>
#include <lib/string.h>

static struct tss_entry bsp_tss;
static uint8_t df_stack[PAGE_SIZE * 4] __attribute__((aligned(16)));
static uint8_t nmi_stack[PAGE_SIZE * 4] __attribute__((aligned(16)));
static uint8_t mce_stack[PAGE_SIZE * 4] __attribute__((aligned(16)));

void tss_init(void)
{
    memset(&bsp_tss, 0, sizeof(bsp_tss));
    bsp_tss.ist[IST_DOUBLE_FAULT - 1] =
        (uint64_t)(uintptr_t)(df_stack + sizeof(df_stack));
    bsp_tss.ist[IST_NMI - 1] =
        (uint64_t)(uintptr_t)(nmi_stack + sizeof(nmi_stack));
    bsp_tss.ist[IST_MCE - 1] =
        (uint64_t)(uintptr_t)(mce_stack + sizeof(mce_stack));
    bsp_tss.iomap_base = sizeof(bsp_tss);
}

void tss_set_rsp0(uintptr_t rsp0)
{
    bsp_tss.rsp[0] = rsp0;
}

struct tss_entry *tss_get_bsp(void)
{
    return &bsp_tss;
}

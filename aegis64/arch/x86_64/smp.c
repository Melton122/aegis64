#include <arch/x86_64/apic.h>
#include <arch/x86_64/gdt.h>
#include <arch/x86_64/idt.h>
#include <arch/x86_64/smp.h>
#include <arch/x86_64/tss.h>
#include <acpi/acpi.h>
#include <kernel/layout.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <sched/sched.h>
#include <sched/thread.h>

extern uint8_t smp_trampoline_bin_start[];
extern uint8_t smp_trampoline_bin_end[];

static volatile int ap_online_flag = 0;

void ap_main(void)
{
    /* AP now in 64-bit mode */
    
    /* Initialize CPU-local structures */
    gdt_init();
    idt_init();
    tss_init();
    /* We should ideally set rsp0 for TSS here, but for now we share or use a placeholder */
    
    apic_init();
    
    printk("smp: AP core %u online\n", apic_get_id());
    
    /* Signal BSP that we are ready */
    ap_online_flag = 1;
    
    /* Enter scheduler */
    sched_schedule();
    
    /* Should not reach here */
    for (;;) __asm__ volatile ("hlt");
}

void smp_init(void)
{
    uint8_t apic_ids[32];
    int n = acpi_get_apic_ids(apic_ids, 32);
    uint8_t bsp_id = apic_get_id();
    
    printk("smp: found %d CPUs, BSP is %u\n", n, bsp_id);
    
    /* Copy trampoline to 0x8000 */
    size_t trampoline_size = smp_trampoline_bin_end - smp_trampoline_bin_start;
    memcpy((void *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE), 
           smp_trampoline_bin_start, trampoline_size);
    
    /* Setup trampoline parameters */
    uint32_t *pml4_ptr = (uint32_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE + 8);
    uint64_t *stack_ptr = (uint64_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE + 16);
    uint64_t *entry_ptr = (uint64_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE + 24);
    
    *pml4_ptr = (uint32_t)virt_to_phys((uintptr_t)vmm_get_kernel_pml4());
    *entry_ptr = (uint64_t)ap_main;
    
    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp_id) continue;
        
        uint8_t target = apic_ids[i];
        printk("smp: booting AP %u...\n", target);
        
        /* Allocate stack for AP */
        void *stack_phys = pmm_alloc_pages(2); /* 16KB stack */
        *stack_ptr = (uint64_t)(PHYS_DIRECT_MAP_BASE + (uintptr_t)stack_phys + 16384);
        
        ap_online_flag = 0;
        
        /* INIT IPI */
        apic_send_ipi(target, 0x00004500); /* Level=1, Assert=1, Trigger=Edge, Type=INIT */
        
        /* Delay (should be 10ms) */
        for (volatile int j = 0; j < 10000000; j++);
        
        /* SIPI IPI */
        uint32_t sipi = 0x00004600 | (uint32_t)(SMP_TRAMPOLINE_BASE >> 12);
        apic_send_ipi(target, sipi);
        
        /* Wait for AP to come online */
        int timeout = 10000000;
        while (!ap_online_flag && timeout--) {
            __asm__ volatile ("pause");
        }
        
        if (ap_online_flag) {
            printk("smp: AP %u booted successfully\n", target);
        } else {
            printk("smp: AP %u failed to boot (timeout)\n", target);
        }
    }
}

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

#define MAX_CPUS 32
static volatile uint32_t ap_online_count = 0;
static volatile uint32_t ap_online_flags[MAX_CPUS];

void ap_main(void)
{
    int cpu_id = apic_get_id();
    printk("smp: AP entered ap_main, LAPIC ID=%d\n", cpu_id);

    /* Initialize CPU-local structures */
    gdt_init();
    idt_init();
    tss_init();

    /* Initialize this AP's idle thread */
    thread_init_ap();

    /* Set TSS RSP0 for this AP core */
    struct thread *cur = thread_current();
    if (cur && cur->kernel_stack)
        tss_set_rsp0((uint64_t)cur->kernel_stack + THREAD_STACK_SIZE);

    apic_init();

    /* Signal BSP that this AP is online (with memory barrier) */
    __sync_synchronize();
    if (cpu_id < MAX_CPUS)
        ap_online_flags[cpu_id] = 1;
    __sync_fetch_and_add(&ap_online_count, 1);
    printk("smp: AP core %u online (%d total)\n", cpu_id, ap_online_count + 1);

    /* Enter scheduler */
    sched_schedule();

    for (;;) __asm__ volatile ("hlt");
}

void smp_init(void)
{
    uint8_t apic_ids[MAX_CPUS];
    int n = acpi_get_apic_ids(apic_ids, MAX_CPUS);
    uint8_t bsp_id = apic_get_id();

    printk("smp: found %d CPUs, BSP is %u\n", n, bsp_id);

    /* Reserve trampoline pages so PMM doesn't overwrite them */
    pmm_reserve(SMP_TRAMPOLINE_BASE, 4096);

    /* Copy trampoline to 0x8000 */
    size_t trampoline_size = smp_trampoline_bin_end - smp_trampoline_bin_start;
    printk("smp: trampoline size=%u bytes, copying to 0x%x\n", (uint32_t)trampoline_size, SMP_TRAMPOLINE_BASE);
    memcpy((void *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE),
           smp_trampoline_bin_start, trampoline_size);

    /* Verify trampoline was copied correctly */
    uint8_t *tramp = (uint8_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE);
    printk("smp: trampoline[0]=0x%02x [32]=0x%02x [33]=0x%02x [34]=0x%02x\n",
           tramp[0], tramp[32], tramp[33], tramp[34]);
    /* Check for the lgdt instruction (0F 01 16) */
    for (int k = 0; k < 64; k++) {
        if (tramp[k] == 0x0F && tramp[k+1] == 0x01 && tramp[k+2] == 0x16) {
            printk("smp: found lgdt at offset %d\n", k);
            break;
        }
    }

    /* Setup trampoline parameters (offsets must match ASM layout) */
    uint32_t *pml4_ptr = (uint32_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE + 8);
    uint64_t *stack_ptr = (uint64_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE + 16);
    uint64_t *entry_ptr = (uint64_t *)(PHYS_DIRECT_MAP_BASE + SMP_TRAMPOLINE_BASE + 24);

    *pml4_ptr = (uint32_t)virt_to_phys((uintptr_t)vmm_get_kernel_pml4());
    *entry_ptr = (uint64_t)ap_main;

    printk("smp: trampoline params: pml4=0x%x stack_ptr=0x%lx entry=0x%lx\n",
           *pml4_ptr, *stack_ptr, *entry_ptr);

    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp_id) continue;

        uint8_t target = apic_ids[i];

        /* Allocate 16KB stack for AP (4 pages) */
        void *stack_phys = pmm_alloc_pages(4);
        if (!stack_phys) {
            printk("smp: failed to allocate stack for AP %u\n", target);
            continue;
        }
        *stack_ptr = (uint64_t)(PHYS_DIRECT_MAP_BASE + (uintptr_t)stack_phys + 16384);

        if (target < MAX_CPUS)
            ap_online_flags[target] = 0;

        __sync_synchronize();

        /* INIT IPI with vector 0xFF (some BIOSes require this) */
        apic_send_ipi(target, 0x000005FF);

        /* Wait >= 10ms */
        for (volatile int j = 0; j < 30000000; j++) __asm__ volatile("pause");

        /* SIPI IPI */
        uint32_t sipi = 0x00000600 | (uint32_t)(SMP_TRAMPOLINE_BASE >> 12);
        apic_send_ipi(target, sipi);

        /* Wait 200us */
        for (volatile int j = 0; j < 50000; j++) __asm__ volatile("pause");

        /* Check if AP came online */
        __sync_synchronize();
        if (target < MAX_CPUS && ap_online_flags[target]) {
            printk("smp: AP %u booted\n", target);
            continue;
        }

        /* Second SIPI */
        apic_send_ipi(target, sipi);
        for (volatile int j = 0; j < 30000000; j++) __asm__ volatile("pause");

        __sync_synchronize();
        if (target < MAX_CPUS && ap_online_flags[target]) {
            printk("smp: AP %u booted on retry\n", target);
        } else {
            printk("smp: AP %u failed\n", target);
        }
    }

    printk("smp: %d CPUs online\n", ap_online_count + 1);
}

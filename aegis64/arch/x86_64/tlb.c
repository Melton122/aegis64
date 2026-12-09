#include <arch/x86_64/apic.h>
#include <arch/x86_64/paging.h>
#include <kernel/atomic.h>
#include <kernel/printk.h>
#include <kernel/spinlock.h>

#define TLB_FLUSH_IPI_VECTOR 0xF0
#define MAX_CPUS 32

/* Per-CPU state for TLB shootdown */
static volatile uint64_t tlb_pending_addr[MAX_CPUS];
static volatile int tlb_flush_done[MAX_CPUS];
static volatile int tlb_requesting_cpu = -1;

void tlb_ipi_handler(void)
{
    int cpu = apic_get_id();

    if (tlb_pending_addr[cpu] == 0) {
        /* Global flush */
        tlb_flush_all();
    } else {
        /* Single-page flush */
        tlb_flush_single(tlb_pending_addr[cpu]);
        tlb_pending_addr[cpu] = 0;
    }

    tlb_flush_done[cpu] = 1;
    apic_eoi();
}

/* Shootdown TLB on all CPUs for a given virtual address */
void tlb_flush_remote(uint64_t addr)
{
    int bsp = apic_get_id();
    uint8_t apic_ids[MAX_CPUS];
    extern int acpi_get_apic_ids(uint8_t *ids, int max);

    int n = acpi_get_apic_ids(apic_ids, MAX_CPUS);

    /* Set pending for all APs */
    int any_pending = 0;
    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp) continue;
        tlb_pending_addr[apic_ids[i]] = addr;
        tlb_flush_done[apic_ids[i]] = 0;
        any_pending = 1;
    }

    if (!any_pending) {
        /* No other CPUs, just flush locally */
        tlb_flush_single(addr);
        return;
    }

    /* Send IPI to all APs */
    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp) continue;
        apic_send_ipi(apic_ids[i], (TLB_FLUSH_IPI_VECTOR) | (0x01 << 14));
    }

    /* Wait for all APs to complete (with timeout) */
    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp) continue;
        for (int timeout = 0; timeout < 100000; timeout++) {
            if (tlb_flush_done[apic_ids[i]]) break;
            __asm__ volatile ("pause");
        }
    }

    /* Flush locally */
    tlb_flush_single(addr);
}

/* Global TLB flush on all CPUs */
void tlb_flush_remote_all(void)
{
    int bsp = apic_get_id();
    uint8_t apic_ids[MAX_CPUS];
    extern int acpi_get_apic_ids(uint8_t *ids, int max);

    int n = acpi_get_apic_ids(apic_ids, MAX_CPUS);

    int any_pending = 0;
    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp) continue;
        tlb_pending_addr[apic_ids[i]] = 0; /* 0 = global flush */
        tlb_flush_done[apic_ids[i]] = 0;
        any_pending = 1;
    }

    if (!any_pending) {
        tlb_flush_all();
        return;
    }

    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp) continue;
        apic_send_ipi(apic_ids[i], (TLB_FLUSH_IPI_VECTOR) | (0x01 << 14));
    }

    for (int i = 0; i < n; i++) {
        if (apic_ids[i] == bsp) continue;
        for (int timeout = 0; timeout < 100000; timeout++) {
            if (tlb_flush_done[apic_ids[i]]) break;
            __asm__ volatile ("pause");
        }
    }

    tlb_flush_all();
}

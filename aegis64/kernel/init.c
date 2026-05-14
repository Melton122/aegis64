#include <arch/x86_64/apic.h>
#include <arch/x86_64/ioapic.h>
#include <arch/x86_64/gdt.h>
#include <arch/x86_64/idt.h>
#include <arch/x86_64/pic.h>
#include <arch/x86_64/stack.h>
#include <arch/x86_64/syscall.h>
#include <arch/x86_64/tss.h>
#include <arch/x86_64/smp.h>
#include <drivers/keyboard.h>
#include <drivers/ahci.h>
#include <acpi/acpi.h>
#include <fs/fat32.h>
#include <fs/ext2.h>
#include <kernel/block.h>
#include <kernel/buf.h>
#include <kernel/pci.h>
#include <drivers/storage/nvme.h>
#include <drivers/audio/hda.h>
#include <drivers/usb/usb.h>
#include <drivers/net/rtl8139.h>
#include <drivers/net/e1000.h>
#include <kernel/pty.h>
#include <kernel/tty.h>
#include <net/net.h>
#include <net/tcp.h>
#include <kernel/device.h>
#include <video/fb.h>
#include <video/gfx.h>
#include <video/wm.h>
#include <drivers/input/mouse.h>
#include <fs/ramfs.h>
#include <fs/vfs.h>
#include <kernel/init.h>
#include <kernel/layout.h>
#include <kernel/multiboot2.h>
#include <kernel/panic.h>
#include <kernel/printk.h>
#include <kernel/process.h>
#include <mm/pmm.h>
#include <mm/slab.h>
#include <mm/vmm.h>
#include <sched/sched.h>
#include <lib/string.h>
#include <sched/thread.h>

#define BSP_KERNEL_STACK_SIZE (PAGE_SIZE * 8)

static uint8_t bsp_kernel_stack[BSP_KERNEL_STACK_SIZE] __attribute__((aligned(16)));

static void kernel_main_on_stack(uint32_t multiboot_magic, uintptr_t multiboot_info);

void kernel_main(uint32_t multiboot_magic, uintptr_t multiboot_info)
{
    kernel_stack_enter(kernel_main_on_stack,
                       multiboot_magic,
                       multiboot_info,
                       bsp_kernel_stack + sizeof(bsp_kernel_stack));
}

static void kernel_main_on_stack(uint32_t multiboot_magic, uintptr_t multiboot_info)
{
    serial_init();
    printk("\nAegis64 entering higher-half kernel\n");
    printk("kernel: base=%p direct_map=%p\n",
           (void *)KERNEL_BASE, (void *)PHYS_DIRECT_MAP_BASE);
    printk("stack: bsp kernel stack=%p\n",
           bsp_kernel_stack + sizeof(bsp_kernel_stack));

    if (multiboot_magic != MULTIBOOT2_BOOTLOADER_MAGIC)
        panic("bad multiboot2 magic");

    /* Phase 0: memory subsystem */
    multiboot_dump_tags(multiboot_info);
    pmm_early_init(multiboot_info);
    pmm_dump_state();
    vmm_init();
    slab_init();
    process_init();

    /* Phase 1: CPU structures */
    tss_init();
    tss_set_rsp0((uintptr_t)(bsp_kernel_stack + sizeof(bsp_kernel_stack)));
    gdt_init();
    idt_init();

    /* Phase 2: ACPI and APIC */
    acpi_init(multiboot_info);
    apic_init();
    ioapic_init();
    apic_timer_init(100);

    /* Phase 3: VFS and filesystem */
    vfs_init();
    ramfs_init();
    vfs_mount("/", ramfs_get_root());
    binit();
    fat32_init();
    ext2_init();
    pty_init();
    tty_init();
    keyboard_init();

    /* Phase 4: scheduler and threads */
    sched_init();
    thread_init();

    /* Phase 5: syscall interface */
    syscall_init();

    /* Enable interrupts */
    __asm__ volatile ("sti");

    /* Initialize SMP */
    smp_init();

    /* Initialize Networking and Multimedia */
    device_init();
    net_init();
    tcp_init();
    
    extern void usb_bus_init(void);
    usb_bus_init();
    
    printk("phase1: registering drivers...\n");
    printk("  rtl8139...\n"); rtl8139_init();
    printk("  e1000...\n");   e1000_init();
    printk("  hda...\n");     hda_init();
    printk("  nvme...\n");    nvme_init();
    printk("  uhci...\n");    uhci_init();
    printk("  usb...\n");     usb_init();
    printk("  usb-hid...\n"); usb_hid_init();

    /* Initialize PCI and AHCI */
    printk("phase1: initializing pci...\n");
    ahci_init();
    pci_init();
    
    /* Mount FAT32 on ahci0 if found */
    printk("phase1: mounting disks...\n");
    struct block_device *disk = block_get("ahci0");
    if (disk) {
        fat32_mount(disk, "/disk");
    }

    /* Initialize GUI */
    printk("phase1: starting gui...\n");
    fb_init(multiboot_info);
    gfx_draw_logo();
    mouse_init();
    wm_init();
    wm_add_window("Aegis64 Terminal", 100, 100, 400, 300, 0xCCCCCC);
    wm_add_window("System Monitor", 550, 50, 200, 150, 0xEEEEEE);

    printk("phase1: all subsystems online\n");

    /* Start GUI Compositor Thread */
    void gui_thread_entry(void *arg) {
        (void)arg;
        while (1) {
            wm_render();
            thread_sleep(16); /* ~60 FPS */
        }
    }
    thread_create("compositor", gui_thread_entry, NULL);

    /* Load init module if present */
    printk("DEBUG: searching for init module...\n");
    
    const struct multiboot_tag_module *mod_tag = NULL;
    {
        uintptr_t tag_addr = multiboot_info + 8; // skip fixed header
        while (tag_addr < multiboot_info + *(uint32_t *)multiboot_info) {
            struct multiboot_tag *tag = (struct multiboot_tag *)tag_addr;
            if (tag->type == MULTIBOOT_TAG_TYPE_MODULE) {
                struct multiboot_tag_module *m = (struct multiboot_tag_module *)tag;
                printk("DEBUG: found module cmdline='%s' addr=%x-%x\n", 
                       m->cmdline, m->mod_start, m->mod_end);
                if (strcmp(m->cmdline, "init") == 0) {
                    mod_tag = m;
                    printk("DEBUG: matched 'init' module!\n");
                    break;
                }
            }
            tag_addr += (tag->size + 7) & ~7; // align to 8
        }
    }
    
    if (mod_tag) {
        uint32_t size = mod_tag->mod_end - mod_tag->mod_start;
        void *mod_data = (void *)(PHYS_DIRECT_MAP_BASE + mod_tag->mod_start);
        printk("DEBUG: mod_data=%p size=%u\n", mod_data, size);
        
        /* Write module to ramfs */
        struct vfs_node *root = ramfs_get_root();
        printk("DEBUG: ramfs root=%p\n", root);
        
        struct vfs_node *init_node = ramfs_create_file(root, "init", mod_data, size);
        printk("DEBUG: init_node=%p\n", init_node);
        
        if (init_node) {
            printk("DEBUG: calling process_create...\n");
            struct process *proc = process_create("/init", mod_data, size);
            printk("DEBUG: process_create returned %p\n", proc);
            
            if (proc) {
                printk("DEBUG: init spawned successfully, yielding to scheduler\n");
                thread_yield();
            } else {
                printk("DEBUG: process_create FAILED\n");
            }
        } else {
            printk("DEBUG: ramfs_create_file FAILED\n");
        }
    } else {
        printk("DEBUG: no 'init' module found in multiboot tags!\n");
    }

    /* Idle loop: the scheduler will preempt us */
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

# Aegis64 Design Notes

## Architecture

- Architecture: x86-64
- Kernel: monolithic, preemptive, higher-half
- Paging: 4-level, 4KB pages with 2MB huge pages for early mappings
- Kernel language: C17 plus x86-64 assembly
- Boot path: Multiboot2 first, UEFI loader later

## Global Memory Layout

| Region | Address |
| --- | --- |
| Kernel base | `0xFFFF800000000000` |
| Kernel text | `0xFFFF800000200000` in Phase 0 |
| Kernel heap | `0xFFFF800001000000` |
| Per-CPU stack area | `0xFFFF800040000000` |
| Physical direct map | `0xFFFF800080000000` |
| MMIO / PCI BAR space | `0xFFFF810000000000` |
| Temporary boot mappings | `0xFFFFF00000000000` |
| Recursive page table mapping | `0xFFFFFF0000000000` |

## Phase 0 Scope

- Multiboot2 header
- Initial 2MB-page identity map
- Low physical trampoline at `0x00100000`
- Initial higher-half map at PML4 index 256
- Long mode enable
- Jump to C `kernel_main`
- Switch from the bootstrap stack to a BSP kernel stack in `.bss`
- COM1 serial output
- `printk` and `panic`
- Multiboot2 tag enumeration
- Multiboot2 memory map normalization
- Early PMM bitmap
- Buddy-backed physical allocation for orders 0-10
- Permanent kernel page tables
- Physical direct map coverage at `0xFFFF800080000000`
- BSP GDT/TSS/IDT scaffolding
- Exception stubs for vectors 0-31
- Page fault panic path with CR2 and register dump
- ACPI MADT discovery
- Local APIC enablement with PIT-calibrated APIC timer interrupt
- VMM unmap/query helpers and TLB invalidation
- Slab allocator with kmalloc/kfree (size classes 8-4096 bytes)
- VFS layer with mount table and path resolution
- In-memory ramfs with dynamic file growth
- Kernel threads with preemptive round-robin scheduler
- SYSCALL/SYSRET entry with GDT user-mode segments

## Phase 0 Milestones (complete)

1. ~~Add local APIC discovery and switch the timer path away from legacy PIC/PIT.~~
2. ~~Add page-table unmap/query helpers and TLB invalidation.~~
3. ~~Start slab allocator on top of PMM pages.~~

## Phase 1 Milestones (complete)

1. ~~VFS layer and initrd/ramfs.~~
2. ~~Kernel threads and a basic round-robin scheduler.~~
3. ~~Syscall entry (SYSCALL/SYSRET) and user-mode transition.~~

## Phase 2 Milestones (complete)

1. ~~ELF loader and user-space process creation.~~
2. ~~Per-process address spaces (user page tables).~~
3. ~~I/O APIC and external interrupt routing.~~
4. ~~PS/2 keyboard driver.~~

## Phase 3 Milestones (complete)

1. ~~Inter-Process Communication (IPC).~~
2. ~~Shell and user-space utilities.~~
3. ~~Disk drivers (AHCI/NVMe).~~
4. ~~Real filesystem support (FAT32/ext2).~~

## Phase 4 Milestones (Advanced Features)

1. **Symmetric Multiprocessing (SMP)**: Booting application processors (APs) and implementing CPU-local variables.
2. **Advanced Memory Management**: Page fault handlers for demand paging, proper `sbrk` implementation, and swapping.
3. **Networking Stack**: Realtek RTL8139 or Intel E1000 driver, plus a basic TCP/IP stack.
4. **Windowing System (GUI)**: Framebuffer graphics, PS/2 mouse driver, and a basic compositor/window manager.
🧭 Phase 5: Stability + Hardware Expansion

Goal: Make the system stable on real machines and expand hardware support.

Core goals
PCI enumeration + driver framework
Better device model (everything becomes a “device object”)
Full disk stack stability (AHCI/NVMe mature driver layer)
USB stack (start with keyboard/mouse class devices)
Improved SMP locking model (spinlocks, mutexes, deadlock safety)
What changes here
Kernel becomes driver-driven architecture
You stop writing “special case code”
Everything becomes modular



OS can reliably boot on multiple machines without breaking

### Phase 6: Memory + Performance Evolution

Goal: Make memory management “production-grade”

Core goals
Demand paging (page faults load pages lazily)
Swap system (disk-backed memory)
Copy-on-write (fork optimization)
Page cache for filesystem
NUMA awareness (optional advanced step)
Advanced additions
Heap isolation per process
Memory protection hardening
Kernel memory auditing/debug mode





### Phase 7: Full Networking Stack

Goal: Turn Aegis64 into a connected system

Core goals
Ethernet driver framework (Intel E1000 / RTL8139)
IP layer (IPv4 first)
TCP + UDP stack
Socket API (BSD-style)
DHCP client
Basic DNS resolver
Optional
Simple HTTP client
Packet filtering firewall


### Phase 8: GUI System (Big Milestone)

Goal: First real desktop environment

Core goals
Framebuffer or GPU driver (basic mode first)
Window manager (tiling or simple floating)
Input system (keyboard + mouse events unified)
Basic compositor
UI toolkit (buttons, windows, text rendering)
First GUI apps
Terminal emulator
File manager
System monitor


Aegis64 becomes visually usable OS

### Phase 9: Userland Ecosystem

Goal: Make it feel like a real OS, not just kernel + GUI

Core goals
Standard C library (libc)
Package system (simple tar-based or custom format)
Shell improvements (pipes, redirection, scripting)
User permissions system (basic UNIX-like model)
Apps
text editor
process manager
settings panel


### Phase 10: Security + Hardening

Goal: Make OS safe and stable

Core goals
User/kernel isolation hardening
ASLR (Address Space Layout Randomization)
Stack canaries
Permission model (users, groups)
Syscall validation layer

### Phase 11: Polishing + Release Build

Goal: Make it presentable as a real OS project

Core goals
Installer (USB / ISO)
Documentation system
Stable release kernel
Branding (Aegis64 Desktop Edition)
GitHub release + changelog system
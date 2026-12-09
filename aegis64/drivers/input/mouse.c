#include <arch/x86_64/io.h>
#include <arch/x86_64/idt.h>
#include <arch/x86_64/ioapic.h>
#include <kernel/printk.h>

#define PS2_DATA    0x60
#define PS2_STATUS  0x64
#define PS2_COMMAND 0x64

static int mouse_x = 0;
static int mouse_y = 0;
static uint8_t mouse_buttons = 0;

static void mouse_wait(uint8_t type)
{
    uint32_t timeout = 100000;
    if (type == 0) {
        while (timeout--) {
            if ((inb(PS2_STATUS) & 1) == 1) return;
        }
    } else {
        while (timeout--) {
            if ((inb(PS2_STATUS) & 2) == 0) return;
        }
    }
}

static void mouse_write(uint8_t val)
{
    mouse_wait(1);
    outb(PS2_COMMAND, 0xD4);
    mouse_wait(1);
    outb(PS2_DATA, val);
}

static uint8_t mouse_read(void)
{
    mouse_wait(0);
    return inb(PS2_DATA);
}

void mouse_handler(void)
{
    static uint8_t packet[3];
    static int state = 0;
    
    uint8_t status = inb(PS2_STATUS);
    if (!(status & 0x01) || !(status & 0x20)) return;

    packet[state++] = inb(PS2_DATA);
    
    if (state == 3) {
        state = 0;
        uint8_t flags = packet[0];
        int8_t dx = (int8_t)packet[1];
        int8_t dy = (int8_t)packet[2];
        
        mouse_buttons = flags & 0x07;
        mouse_x += dx;
        mouse_y -= dy; /* Y is inverted in PS/2 */
        
        /* Clamp to screen (handled in GUI layer) */
    }
}

void mouse_init(void)
{
    uint8_t status;

    /* Enable the auxiliary mouse device */
    mouse_wait(1);
    outb(PS2_COMMAND, 0xA8);

    /* Enable interrupts */
    mouse_wait(1);
    outb(PS2_COMMAND, 0x20);
    mouse_wait(0);
    status = (inb(PS2_DATA) | 2);
    mouse_wait(1);
    outb(PS2_COMMAND, 0x60);
    mouse_wait(1);
    outb(PS2_DATA, status);

    /* Tell the mouse to use default settings */
    mouse_write(0xF6);
    mouse_read();

    /* Enable data reporting */
    mouse_write(0xF4);
    mouse_read();

    /* Register interrupt (IRQ 12) */
    idt_register_irq_handler(32 + 12, mouse_handler);
    ioapic_set_redirection(12, 32 + 12, 0);

    printk("mouse: PS/2 mouse initialized\n");
}

int mouse_get_x(void) { return mouse_x; }
int mouse_get_y(void) { return mouse_y; }
uint8_t mouse_get_buttons(void) { return mouse_buttons; }

void mouse_update_state(int dx, int dy, int buttons)
{
    mouse_x += dx;
    mouse_y -= dy;
    mouse_buttons = buttons & 0x07;
}

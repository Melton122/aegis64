#include <arch/x86_64/io.h>
#include <arch/x86_64/ioapic.h>
#include <drivers/keyboard.h>
#include <kernel/printk.h>
#include <sched/thread.h>

#define KBD_DATA_PORT 0x60
#define KBD_STATUS_PORT 0x64

#define KBD_BUFFER_SIZE 256
static char kbd_buffer[KBD_BUFFER_SIZE];
static volatile uint32_t kbd_head = 0;
static volatile uint32_t kbd_tail = 0;

static const char scancode_ascii[] = {
    0, 27, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0, 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`', 0, '\\',
    'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0, '*', 0, ' '
};

void keyboard_init(void)
{
    /* Clear any pending byte in the PS/2 controller to enable future interrupts */
    (void)inb(KBD_DATA_PORT);

    /* Set up redirection for IRQ1 (Keyboard) to vector 33 */
    ioapic_set_redirection(1, 33, 0); /* Redir IRQ1 -> Vector 33, Local APIC 0 */
    printk("keyboard: driver initialized, IRQ1 routed to vector 33\n");
}

void keyboard_push_char(char c)
{
    uint32_t next_head = (kbd_head + 1) % KBD_BUFFER_SIZE;
    if (next_head != kbd_tail) {
        kbd_buffer[kbd_head] = c;
        kbd_head = next_head;
    }
}

void keyboard_handler(void)
{
    uint8_t scancode = inb(KBD_DATA_PORT);
    /* FIXED: Removed debug printk that floods the TTY and mixes with shell input */
    
    if (!(scancode & 0x80)) { /* Key press */
        if (scancode < sizeof(scancode_ascii)) {
            char c = scancode_ascii[scancode];
            if (c) {
                uint32_t next_head = (kbd_head + 1) % KBD_BUFFER_SIZE;
                if (next_head != kbd_tail) {
                    kbd_buffer[kbd_head] = c;
                    kbd_head = next_head;
                }
            }
        }
    }
}

extern int serial_has_data(void);
extern char serial_getc(void);

char keyboard_getc(void)
{
    while (kbd_head == kbd_tail) {
        if (serial_has_data()) {
            return serial_getc();
        }
        thread_yield();
    }

    char c = kbd_buffer[kbd_tail];
    kbd_tail = (kbd_tail + 1) % KBD_BUFFER_SIZE;
    return c;
}

int keyboard_getc_nonblock(void)
{
    if (serial_has_data()) return serial_getc();
    if (kbd_head == kbd_tail) return -1;
    char c = kbd_buffer[kbd_tail];
    kbd_tail = (kbd_tail + 1) % KBD_BUFFER_SIZE;
    return c;
}

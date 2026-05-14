#include <video/fb.h>
#include <kernel/multiboot2.h>
#include <kernel/printk.h>
#include <mm/pmm.h>
#include <mm/vmm.h>
#include <lib/string.h>

static uint32_t *front_buffer = NULL;
static uint32_t *back_buffer = NULL;
static uint32_t width, height, pitch, bpp;
static size_t fb_size;

void fb_init(uintptr_t mb_addr)
{
    const struct multiboot_tag_framebuffer *fb_tag = 
        (const struct multiboot_tag_framebuffer *)multiboot_find_tag(mb_addr, MULTIBOOT_TAG_TYPE_FRAMEBUFFER);
    
    if (!fb_tag) {
        printk("fb: no framebuffer tag found\n");
        return;
    }

    width = fb_tag->width;
    height = fb_tag->height;
    pitch = fb_tag->pitch;
    bpp = fb_tag->bpp;
    fb_size = height * pitch;

    printk("fb: %ux%u %u-bpp, addr=%p, pitch=%u\n", width, height, bpp, (void *)fb_tag->addr, pitch);

    /* Map the framebuffer physically.
       Actually, in Aegis64, we have a physical direct map at PHYS_DIRECT_MAP_BASE. */
    front_buffer = (uint32_t *)phys_to_virt(fb_tag->addr);

    /* Allocate back buffer */
    /* fb_size might be large (e.g. 1024x768x4 = 3MB). 
       We use pmm_alloc_pages. */
    size_t pages = (fb_size + PAGE_SIZE - 1) / PAGE_SIZE;
    void *back_phys = pmm_alloc_pages(pages);
    if (!back_phys) {
        printk("fb: failed to allocate back buffer\n");
        return;
    }
    back_buffer = (uint32_t *)phys_to_virt((uintptr_t)back_phys);
    memset(back_buffer, 0, fb_size);

    printk("fb: initialized with double buffering\n");
}

void fb_put_pixel(uint32_t x, uint32_t y, uint32_t color)
{
    if (x >= width || y >= height) return;
    back_buffer[y * (pitch / 4) + x] = color;
}

void fb_clear(uint32_t color)
{
    /* Optimized clear */
    for (size_t i = 0; i < fb_size / 4; i++) {
        back_buffer[i] = color;
    }
}

void fb_swap_buffers(void)
{
    memcpy(front_buffer, back_buffer, fb_size);
}

void fb_present(uint32_t *buffer)
{
    if (!front_buffer || !buffer)
        return;

    memcpy(front_buffer, buffer, fb_size);
}

uint32_t fb_get_width(void) { return width; }
uint32_t fb_get_height(void) { return height; }

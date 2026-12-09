#include <kernel/block.h>
#include <kernel/printk.h>
#include <lib/string.h>

#define MAX_BLOCK_DEVS 16
static struct block_device *devices[MAX_BLOCK_DEVS];
static int num_devices = 0;

void block_register(struct block_device *dev)
{
    if (num_devices < MAX_BLOCK_DEVS) {
        dev->id = num_devices + 1;
        devices[num_devices++] = dev;
        printk("block: registered device %s (id=%u blocks=%lu size=%lu)\n", 
               dev->name, dev->id, dev->total_blocks, dev->block_size);
    }
}

struct block_device *block_get(const char *name)
{
    for (int i = 0; i < num_devices; i++) {
        if (strcmp(devices[i]->name, name) == 0) {
            return devices[i];
        }
    }
    return NULL;
}

struct block_device *block_get_by_id(uint32_t id)
{
    for (int i = 0; i < num_devices; i++) {
        if (devices[i]->id == id) {
            return devices[i];
        }
    }
    return NULL;
}

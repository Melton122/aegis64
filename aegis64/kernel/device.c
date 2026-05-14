#include <kernel/device.h>
#include <kernel/printk.h>
#include <lib/string.h>

static struct list_head busses = LIST_HEAD_INIT(busses);

void device_init(void)
{
    printk("device: unified device model initialized\n");
}

void bus_register(struct bus *bus)
{
    list_init(&bus->devices);
    list_init(&bus->drivers);
    list_add_tail(&bus->node, &busses);
    printk("device: registered bus %s\n", bus->name);
}

static void device_probe(struct device *dev)
{
    struct driver *drv;
    list_for_each_entry(drv, &dev->bus->drivers, node) {
        if (dev->bus->match(dev, drv)) {
            if (drv->probe(dev) == 0) {
                dev->driver = drv;
                printk("device: %s bound to driver %s\n", dev->name, drv->name);
                return;
            }
        }
    }
}

void device_register(struct device *dev)
{
    list_init(&dev->children);
    list_add_tail(&dev->node, &dev->bus->devices);
    device_probe(dev);
}

void driver_register(struct driver *drv)
{
    list_add_tail(&drv->node, &drv->bus->drivers);
    
    /* Try to bind to existing devices */
    struct device *dev;
    list_for_each_entry(dev, &drv->bus->devices, node) {
        if (!dev->driver) {
            if (drv->bus->match(dev, drv)) {
                if (drv->probe(dev) == 0) {
                    dev->driver = drv;
                    printk("device: %s bound to driver %s (post-reg)\n", dev->name, drv->name);
                }
            }
        }
    }
}

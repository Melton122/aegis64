#ifndef AEGIS64_KERNEL_DEVICE_H
#define AEGIS64_KERNEL_DEVICE_H

#include <kernel/types.h>
#include <lib/list.h>

struct device;
struct driver;

struct device {
    char name[64];
    struct device *parent;
    struct list_head children;
    struct list_head node;
    
    struct bus *bus;
    struct driver *driver;
    void *priv;
    int (*ioctl)(struct device *dev, int request, void *arg);
};

struct driver {
    char name[64];
    struct bus *bus;
    
    int (*probe)(struct device *dev);
    int (*remove)(struct device *dev);
    
    struct list_head node;
};

struct bus {
    char name[32];
    struct list_head devices;
    struct list_head drivers;
    struct list_head node;
    
    int (*match)(struct device *dev, struct driver *drv);
};

void device_init(void);
void device_register(struct device *dev);
void driver_register(struct driver *drv);
void bus_register(struct bus *bus);

#endif

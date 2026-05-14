#include <fs/fat32.h>
#include <fs/vfs.h>
#include <kernel/block.h>
#include <kernel/printk.h>
#include <lib/string.h>
#include <mm/slab.h>

struct fat32_bpb {
    uint8_t  jmp[3];
    char     oem[8];
    uint16_t bytes_per_sector;
    uint8_t  sectors_per_cluster;
    uint16_t reserved_sectors;
    uint8_t  fat_count;
    uint16_t dir_entries;
    uint16_t total_sectors_16;
    uint8_t  media_descriptor;
    uint16_t sectors_per_fat_16;
    uint16_t sectors_per_track;
    uint16_t heads;
    uint32_t hidden_sectors;
    uint32_t total_sectors_32;
    /* FAT32 extended BPB */
    uint32_t sectors_per_fat_32;
    uint16_t ext_flags;
    uint16_t fs_version;
    uint32_t root_cluster;
    uint16_t fs_info;
    uint16_t backup_boot_sector;
    uint8_t  reserved[12];
    uint8_t  drive_number;
    uint8_t  reserved1;
    uint8_t  boot_signature;
    uint32_t volume_id;
    char     volume_label[11];
    char     fs_type[8];
} __attribute__((packed));

struct fat32_dir_entry {
    char     name[11];
    uint8_t  attr;
    uint8_t  nt_res;
    uint8_t  crt_time_tenth;
    uint16_t crt_time;
    uint16_t crt_date;
    uint16_t lst_acc_date;
    uint16_t cluster_hi;
    uint16_t wrt_time;
    uint16_t wrt_date;
    uint16_t cluster_lo;
    uint32_t size;
} __attribute__((packed));

#define FAT_ATTR_READ_ONLY 0x01
#define FAT_ATTR_HIDDEN    0x02
#define FAT_ATTR_SYSTEM    0x04
#define FAT_ATTR_VOLUME_ID 0x08
#define FAT_ATTR_DIRECTORY 0x10
#define FAT_ATTR_ARCHIVE   0x20
#define FAT_ATTR_LFN       (FAT_ATTR_READ_ONLY | FAT_ATTR_HIDDEN | FAT_ATTR_SYSTEM | FAT_ATTR_VOLUME_ID)

struct fat32_fs {
    struct block_device *dev;
    uint32_t fat_start_lba;
    uint32_t data_start_lba;
    uint32_t root_cluster;
    uint32_t cluster_size;
    uint32_t sectors_per_cluster;
    uint8_t *fat_cache;
};

struct fat32_node_priv {
    struct fat32_fs *fs;
    uint32_t first_cluster;
};

static uint32_t cluster_to_lba(struct fat32_fs *fs, uint32_t cluster)
{
    return fs->data_start_lba + (cluster - 2) * fs->sectors_per_cluster;
}

static uint32_t get_next_cluster(struct fat32_fs *fs, uint32_t cluster)
{
    /* For simplicity, assume the FAT fits in our simple cache or read it per access.
       Since we don't have a large cache, we'll read the specific FAT sector. */
    uint32_t fat_offset = cluster * 4;
    uint32_t fat_sector = fs->fat_start_lba + (fat_offset / 512);
    uint32_t ent_offset = fat_offset % 512;
    
    uint8_t sector[512];
    fs->dev->read_blocks(fs->dev, fat_sector, 1, sector);
    
    uint32_t next = *(uint32_t *)&sector[ent_offset] & 0x0FFFFFFF;
    return (next >= 0x0FFFFFF8) ? 0 : next;
}

static int fat32_read_cluster(struct fat32_fs *fs, uint32_t cluster, void *buf)
{
    uint32_t lba = cluster_to_lba(fs, cluster);
    return fs->dev->read_blocks(fs->dev, lba, fs->sectors_per_cluster, buf);
}

static void parse_fat_name(const char *fat_name, char *out)
{
    int i, j = 0;
    for (i = 0; i < 8; i++) {
        if (fat_name[i] == ' ') break;
        out[j++] = fat_name[i];
    }
    if (fat_name[8] != ' ') {
        out[j++] = '.';
        for (i = 8; i < 11; i++) {
            if (fat_name[i] == ' ') break;
            out[j++] = fat_name[i];
        }
    }
    out[j] = '\0';
    
    /* Convert to lowercase for convenience */
    for (i = 0; out[i]; i++) {
        if (out[i] >= 'A' && out[i] <= 'Z') out[i] += 32;
    }
}

static struct vfs_node *fat32_lookup(struct vfs_node *dir, const char *name)
{
    struct fat32_node_priv *priv = dir->private;
    struct fat32_fs *fs = priv->fs;
    uint32_t cluster = priv->first_cluster;
    
    uint8_t *buf = kmalloc(fs->cluster_size);
    if (!buf) return NULL;
    
    while (cluster) {
        fat32_read_cluster(fs, cluster, buf);
        
        struct fat32_dir_entry *entries = (struct fat32_dir_entry *)buf;
        int num_entries = fs->cluster_size / sizeof(struct fat32_dir_entry);
        
        for (int i = 0; i < num_entries; i++) {
            if (entries[i].name[0] == 0x00) goto not_found; /* End of directory */
            if (entries[i].name[0] == (char)0xE5) continue; /* Deleted entry */
            if (entries[i].attr == FAT_ATTR_LFN) continue;  /* LFN (skip for now) */
            
            char parsed_name[13];
            parse_fat_name(entries[i].name, parsed_name);
            
            if (strcmp(parsed_name, name) == 0) {
                /* Found it */
                struct vfs_node *node = kmalloc(sizeof(*node));
                memset(node, 0, sizeof(*node));
                strcpy(node->name, parsed_name);
                
                node->type = (entries[i].attr & FAT_ATTR_DIRECTORY) ? VFS_DIR : VFS_FILE;
                node->size = entries[i].size;
                node->ops = dir->ops;
                node->parent = dir;
                
                struct fat32_node_priv *new_priv = kmalloc(sizeof(*new_priv));
                new_priv->fs = fs;
                new_priv->first_cluster = ((uint32_t)entries[i].cluster_hi << 16) | entries[i].cluster_lo;
                node->private = new_priv;
                
                kfree(buf);
                return node;
            }
        }
        
        cluster = get_next_cluster(fs, cluster);
    }
    
not_found:
    kfree(buf);
    return NULL;
}

static int fat32_read(struct vfs_node *node, uint64_t offset, uint64_t size, void *buf)
{
    if (offset >= node->size) return 0;
    if (offset + size > node->size) size = node->size - offset;
    
    struct fat32_node_priv *priv = node->private;
    struct fat32_fs *fs = priv->fs;
    uint32_t cluster = priv->first_cluster;
    
    /* Skip clusters to reach offset */
    uint32_t cluster_offset = offset / fs->cluster_size;
    while (cluster_offset--) {
        cluster = get_next_cluster(fs, cluster);
        if (!cluster) return 0;
    }
    
    uint8_t *cluster_buf = kmalloc(fs->cluster_size);
    if (!cluster_buf) return -1;
    
    uint64_t bytes_read = 0;
    uint32_t current_offset = offset % fs->cluster_size;
    
    while (bytes_read < size && cluster) {
        fat32_read_cluster(fs, cluster, cluster_buf);
        
        uint32_t to_copy = fs->cluster_size - current_offset;
        if (bytes_read + to_copy > size) to_copy = size - bytes_read;
        
        memcpy((uint8_t *)buf + bytes_read, cluster_buf + current_offset, to_copy);
        
        bytes_read += to_copy;
        current_offset = 0;
        cluster = get_next_cluster(fs, cluster);
    }
    
    kfree(cluster_buf);
    return bytes_read;
}

static struct vfs_ops fat32_ops = {
    .read = fat32_read,
    .write = NULL, /* Read-only for now */
    .lookup = fat32_lookup,
    .readdir = NULL, /* Skip readdir for simplicity */
    .create = NULL
};

int fat32_mount(struct block_device *dev, const char *mount_point)
{
    uint8_t sector[512];
    if (dev->read_blocks(dev, 0, 1, sector) < 0) return -1;
    
    struct fat32_bpb *bpb = (struct fat32_bpb *)sector;
    
    if (bpb->bytes_per_sector != 512) {
        printk("fat32: unsupported sector size %u\n", bpb->bytes_per_sector);
        return -1;
    }
    
    struct fat32_fs *fs = kmalloc(sizeof(*fs));
    fs->dev = dev;
    fs->sectors_per_cluster = bpb->sectors_per_cluster;
    fs->cluster_size = fs->sectors_per_cluster * 512;
    fs->fat_start_lba = bpb->reserved_sectors;
    fs->data_start_lba = fs->fat_start_lba + (bpb->fat_count * bpb->sectors_per_fat_32);
    fs->root_cluster = bpb->root_cluster;
    fs->fat_cache = NULL;
    
    struct vfs_node *root = kmalloc(sizeof(*root));
    memset(root, 0, sizeof(*root));
    strcpy(root->name, "/");
    root->type = VFS_DIR;
    root->ops = &fat32_ops;
    
    struct fat32_node_priv *priv = kmalloc(sizeof(*priv));
    priv->fs = fs;
    priv->first_cluster = fs->root_cluster;
    root->private = priv;
    
    vfs_mount(mount_point, root);
    printk("fat32: mounted device %s at %s\n", dev->name, mount_point);
    return 0;
}

void fat32_init(void)
{
    printk("fat32: filesystem driver registered\n");
}

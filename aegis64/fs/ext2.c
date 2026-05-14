#include <fs/ext2.h>
#include <kernel/printk.h>
#include <mm/slab.h>
#include <lib/string.h>

struct ext2_superblock {
    uint32_t inodes_count;
    uint32_t blocks_count;
    uint32_t r_blocks_count;
    uint32_t free_blocks_count;
    uint32_t free_inodes_count;
    uint32_t first_data_block;
    uint32_t log_block_size;
    uint32_t log_frag_size;
    uint32_t blocks_per_group;
    uint32_t frags_per_group;
    uint32_t inodes_per_group;
    uint32_t mtime;
    uint32_t wtime;
    uint16_t mnt_count;
    uint16_t max_mnt_count;
    uint16_t magic;
    uint16_t state;
    uint16_t errors;
    uint16_t minor_rev_level;
    uint32_t lastcheck;
    uint32_t checkinterval;
    uint32_t creator_os;
    uint32_t rev_level;
    uint16_t def_resuid;
    uint16_t def_resgid;
} __attribute__((packed));

struct ext2_block_group_desc {
    uint32_t block_bitmap;
    uint32_t inode_bitmap;
    uint32_t inode_table;
    uint16_t free_blocks_count;
    uint16_t free_inodes_count;
    uint16_t used_dirs_count;
    uint16_t pad;
    uint8_t  reserved[12];
} __attribute__((packed));

struct ext2_inode {
    uint16_t mode;
    uint16_t uid;
    uint32_t size;
    uint32_t atime;
    uint32_t ctime;
    uint32_t mtime;
    uint32_t dtime;
    uint16_t gid;
    uint16_t links_count;
    uint32_t blocks;
    uint32_t flags;
    uint32_t osd1;
    uint32_t block[15];
    uint32_t generation;
    uint32_t file_acl;
    uint32_t dir_acl;
    uint32_t faddr;
    uint8_t  osd2[12];
} __attribute__((packed));

struct ext2_dir_entry {
    uint32_t inode;
    uint16_t rec_len;
    uint8_t  name_len;
    uint8_t  file_type;
    char     name[];
} __attribute__((packed));

#define EXT2_MAGIC 0xEF53

void ext2_init(void)
{
    printk("ext2: filesystem driver initialized\n");
}

struct ext2_vnode {
    struct vfs_node vnode;
    struct block_device *dev;
    uint32_t ino;
    struct ext2_inode inode;
};

static struct vfs_ops ext2_vnode_ops;

static int ext2_read_bytes(struct block_device *dev, uint64_t byte_offset,
                           void *buf, size_t size)
{
    uint8_t sector[512];
    uint8_t *out = buf;

    while (size) {
        uint64_t lba = byte_offset / 512;
        uint64_t sector_offset = byte_offset % 512;
        size_t chunk = 512 - sector_offset;

        if (chunk > size)
            chunk = size;

        if (dev->read_blocks(dev, lba, 1, sector) < 0)
            return -1;

        memcpy(out, sector + sector_offset, chunk);
        out += chunk;
        byte_offset += chunk;
        size -= chunk;
    }

    return 0;
}

struct vfs_node *ext2_mount(struct block_device *dev)
{
    struct ext2_superblock sb;
    if (ext2_read_bytes(dev, 1024, &sb, sizeof(sb)) < 0)
        return NULL;
    
    if (sb.magic != EXT2_MAGIC) return NULL;
    
    struct ext2_vnode *root = kmalloc(sizeof(struct ext2_vnode));
    memset(root, 0, sizeof(*root));
    root->dev = dev;
    root->ino = 2; /* Root Inode */
    root->vnode.ops = &ext2_vnode_ops;
    root->vnode.type = VFS_DIR;
    
    return &root->vnode;
}

void ext2_read_inode(struct block_device *dev, struct ext2_superblock *sb, uint32_t ino, struct ext2_inode *inode)
{
    uint32_t index = (ino - 1) % sb->inodes_per_group;
    uint32_t block_size = 1024 << sb->log_block_size;
    
    struct ext2_block_group_desc bgd;
    uint32_t bgd_block = (sb->log_block_size == 0) ? 2 : 1;
    ext2_read_bytes(dev, (uint64_t)bgd_block * block_size, &bgd, sizeof(bgd));
    
    uint32_t inode_table_block = bgd.inode_table;
    uint32_t offset = index * sizeof(struct ext2_inode);
    
    ext2_read_bytes(dev, (uint64_t)inode_table_block * block_size + offset,
                    inode, sizeof(struct ext2_inode));
}

struct vfs_node *ext2_lookup(struct vfs_node *parent, const char *name)
{
    struct ext2_vnode *pv = (struct ext2_vnode *)parent;
    struct ext2_inode *pi = &pv->inode;
    
    /* Simplified directory reading (only first direct block) */
    uint32_t block = pi->block[0];
    if (block == 0) return NULL;
    
    uint8_t buffer[1024]; /* Assuming 1KB block size for simplicity */
    if (ext2_read_bytes(pv->dev, (uint64_t)block * 1024, buffer, sizeof(buffer)) < 0)
        return NULL;
    
    struct ext2_dir_entry *de = (struct ext2_dir_entry *)buffer;
    uint32_t offset = 0;
    
    while (offset < 1024) {
        if (de->inode != 0) {
            if (strlen(name) == de->name_len &&
                memcmp(de->name, name, de->name_len) == 0) {
                struct ext2_vnode *new_v = kmalloc(sizeof(struct ext2_vnode));
                new_v->dev = pv->dev;
                new_v->ino = de->inode;
                new_v->vnode.ops = &ext2_vnode_ops;
                /* We would read the inode here... */
                return &new_v->vnode;
            }
        }
        offset += de->rec_len;
        de = (struct ext2_dir_entry *)(buffer + offset);
    }
    
    return NULL;
}

static int ext2_read(struct vfs_node *node, uint64_t offset, uint64_t count, void *buf)
{
    struct ext2_vnode *ev = (struct ext2_vnode *)node;
    struct ext2_inode *ei = &ev->inode;
    
    if (offset >= ei->size) return 0;
    if (offset + count > ei->size) count = ei->size - offset;
    
    uint32_t block_size = 1024 << 0;
    uint32_t block_idx = offset / block_size;
    uint32_t block_offset = offset % block_size;
    
    uint32_t disk_block;
    if (block_idx < 12) {
        disk_block = ei->block[block_idx];
    } else if (block_idx < 12 + 256) {
        /* Single Indirect Block */
        uint32_t indirect_block = ei->block[12];
        uint32_t indirect_buf[256];
        if (ext2_read_bytes(ev->dev, (uint64_t)indirect_block * 1024,
                            indirect_buf, sizeof(indirect_buf)) < 0)
            return -1;
        disk_block = indirect_buf[block_idx - 12];
    } else {
        return -1; /* Double indirect not yet supported */
    }
    
    uint8_t temp_buf[1024];
    if (ext2_read_bytes(ev->dev, (uint64_t)disk_block * 1024,
                        temp_buf, block_size) < 0)
        return -1;
    
    size_t to_copy = (count > block_size - block_offset) ? (block_size - block_offset) : count;
    memcpy(buf, temp_buf + block_offset, to_copy);
    
    return to_copy;
}

static struct vfs_ops ext2_vnode_ops = {
    .lookup = ext2_lookup,
    .read = ext2_read,
};

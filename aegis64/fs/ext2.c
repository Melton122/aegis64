#include <fs/ext2.h>
#include <fs/vfs.h>
#include <kernel/block.h>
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

struct ext2_fs {
    struct block_device *dev;
    uint32_t block_size;
    uint32_t inodes_per_group;
    uint32_t blocks_per_group;
    uint32_t num_groups;
    struct ext2_superblock sb;
    struct ext2_block_group_desc *bgds;
};

struct ext2_vnode {
    struct vfs_node vnode;
    struct ext2_fs *fs;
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

        if (chunk > size) chunk = size;

        if (dev->read_blocks(dev, lba, 1, sector) < 0)
            return -1;

        memcpy(out, sector + sector_offset, chunk);
        out += chunk;
        byte_offset += chunk;
        size -= chunk;
    }

    return 0;
}

void ext2_read_inode(struct ext2_fs *fs, uint32_t ino, struct ext2_inode *inode)
{
    uint32_t group = (ino - 1) / fs->inodes_per_group;
    uint32_t index = (ino - 1) % fs->inodes_per_group;

    if (group >= fs->num_groups) return;

    uint32_t inode_table_block = fs->bgds[group].inode_table;
    uint64_t offset = (uint64_t)inode_table_block * fs->block_size +
                      (uint64_t)index * sizeof(struct ext2_inode);

    ext2_read_bytes(fs->dev, offset, inode, sizeof(struct ext2_inode));
}

struct vfs_node *ext2_mount(struct block_device *dev)
{
    struct ext2_superblock sb;
    if (ext2_read_bytes(dev, 1024, &sb, sizeof(sb)) < 0)
        return NULL;

    if (sb.magic != EXT2_MAGIC) return NULL;

    struct ext2_fs *fs = kmalloc(sizeof(*fs));
    memset(fs, 0, sizeof(*fs));
    fs->dev = dev;
    fs->block_size = 1024 << sb.log_block_size;
    fs->sb = sb;
    fs->inodes_per_group = sb.inodes_per_group;
    fs->blocks_per_group = sb.blocks_per_group;
    fs->num_groups = (sb.blocks_count + sb.blocks_per_group - 1) / sb.blocks_per_group;

    /* Read block group descriptors */
    uint32_t bgd_start = (sb.log_block_size == 0) ? 2 : 1;
    size_t bgd_size = fs->num_groups * sizeof(struct ext2_block_group_desc);
    fs->bgds = kmalloc(bgd_size);
    ext2_read_bytes(dev, (uint64_t)bgd_start * fs->block_size, fs->bgds, bgd_size);

    /* Read root inode */
    struct ext2_vnode *root = kmalloc(sizeof(struct ext2_vnode));
    memset(root, 0, sizeof(*root));
    root->fs = fs;
    root->ino = 2;
    root->vnode.ops = &ext2_vnode_ops;
    root->vnode.type = VFS_DIR;
    ext2_read_inode(fs, 2, &root->inode);
    root->vnode.size = root->inode.size;

    printk("ext2: mounted, block_size=%u, groups=%u, inodes=%u\n",
           fs->block_size, fs->num_groups, sb.inodes_count);

    return &root->vnode;
}

struct vfs_node *ext2_lookup(struct vfs_node *parent, const char *name)
{
    struct ext2_vnode *pv = (struct ext2_vnode *)parent;
    struct ext2_inode *pi = &pv->inode;

    uint32_t block = pi->block[0];
    if (block == 0) return NULL;

    uint8_t *buffer = kmalloc(pv->fs->block_size);
    if (!buffer) return NULL;

    if (ext2_read_bytes(pv->fs->dev, (uint64_t)block * pv->fs->block_size,
                        buffer, pv->fs->block_size) < 0) {
        kfree(buffer);
        return NULL;
    }

    struct ext2_dir_entry *de = (struct ext2_dir_entry *)buffer;
    uint32_t offset = 0;

    while (offset < pv->fs->block_size) {
        if (de->inode != 0) {
            if (strlen(name) == de->name_len &&
                memcmp(de->name, name, de->name_len) == 0) {
                struct ext2_vnode *new_v = kmalloc(sizeof(struct ext2_vnode));
                memset(new_v, 0, sizeof(*new_v));
                new_v->fs = pv->fs;
                new_v->ino = de->inode;
                new_v->vnode.ops = &ext2_vnode_ops;
                new_v->vnode.type = (de->file_type == 2) ? VFS_DIR : VFS_FILE;

                /* Read the inode */
                ext2_read_inode(pv->fs, de->inode, &new_v->inode);
                new_v->vnode.size = new_v->inode.size;

                kfree(buffer);
                return &new_v->vnode;
            }
        }
        if (de->rec_len == 0) break;
        offset += de->rec_len;
        de = (struct ext2_dir_entry *)(buffer + offset);
    }

    kfree(buffer);
    return NULL;
}

static int ext2_read(struct vfs_node *node, uint64_t offset, uint64_t count, void *buf)
{
    struct ext2_vnode *ev = (struct ext2_vnode *)node;
    struct ext2_inode *ei = &ev->inode;

    if (offset >= ei->size) return 0;
    if (offset + count > ei->size) count = ei->size - offset;

    uint32_t block_size = ev->fs->block_size;
    uint32_t blocks_per_indirect = block_size / 4;
    uint32_t block_idx = offset / block_size;
    uint32_t block_offset = offset % block_size;

    uint32_t disk_block;
    if (block_idx < 12) {
        disk_block = ei->block[block_idx];
    } else if (block_idx < 12 + blocks_per_indirect) {
        /* Single indirect */
        uint32_t indirect_buf[blocks_per_indirect];
        if (ext2_read_bytes(ev->fs->dev, (uint64_t)ei->block[12] * block_size,
                            indirect_buf, sizeof(indirect_buf)) < 0)
            return -1;
        disk_block = indirect_buf[block_idx - 12];
    } else if (block_idx < 12 + blocks_per_indirect + blocks_per_indirect * blocks_per_indirect) {
        /* Double indirect */
        uint32_t idx = block_idx - 12 - blocks_per_indirect;
        uint32_t l1 = idx / blocks_per_indirect;
        uint32_t l2 = idx % blocks_per_indirect;

        uint32_t l1_buf[blocks_per_indirect];
        if (ext2_read_bytes(ev->fs->dev, (uint64_t)ei->block[13] * block_size,
                            l1_buf, sizeof(l1_buf)) < 0)
            return -1;

        uint32_t l2_buf[blocks_per_indirect];
        if (ext2_read_bytes(ev->fs->dev, (uint64_t)l1_buf[l1] * block_size,
                            l2_buf, sizeof(l2_buf)) < 0)
            return -1;

        disk_block = l2_buf[l2];
    } else {
        return -1;
    }

    uint8_t *temp_buf = kmalloc(block_size);
    if (!temp_buf) return -1;

    if (ext2_read_bytes(ev->fs->dev, (uint64_t)disk_block * block_size,
                        temp_buf, block_size) < 0) {
        kfree(temp_buf);
        return -1;
    }

    size_t to_copy = (count > block_size - block_offset) ? (block_size - block_offset) : count;
    memcpy(buf, temp_buf + block_offset, to_copy);
    kfree(temp_buf);

    return to_copy;
}

static int ext2_readdir(struct vfs_node *node, uint32_t index, struct dirent *out)
{
    struct ext2_vnode *ev = (struct ext2_vnode *)node;
    struct ext2_inode *ei = &ev->inode;

    uint32_t block = ei->block[0];
    if (block == 0) return -1;

    uint8_t *buffer = kmalloc(ev->fs->block_size);
    if (!buffer) return -1;

    if (ext2_read_bytes(ev->fs->dev, (uint64_t)block * ev->fs->block_size,
                        buffer, ev->fs->block_size) < 0) {
        kfree(buffer);
        return -1;
    }

    struct ext2_dir_entry *de = (struct ext2_dir_entry *)buffer;
    uint32_t offset = 0;
    uint32_t entry_idx = 0;

    while (offset < ev->fs->block_size) {
        if (de->inode != 0) {
            if (entry_idx == index) {
                memset(out, 0, sizeof(*out));
                memcpy(out->name, de->name, de->name_len);
                out->name[de->name_len] = '\0';
                out->inode = de->inode;
                out->type = (de->file_type == 2) ? VFS_DIR : VFS_FILE;

                kfree(buffer);
                return 0;
            }
            entry_idx++;
        }
        if (de->rec_len == 0) break;
        offset += de->rec_len;
        de = (struct ext2_dir_entry *)(buffer + offset);
    }

    kfree(buffer);
    return -1;
}

static struct vfs_ops ext2_vnode_ops = {
    .lookup = ext2_lookup,
    .read = ext2_read,
    .readdir = ext2_readdir,
};

void ext2_init(void)
{
    printk("ext2: filesystem driver initialized\n");
}

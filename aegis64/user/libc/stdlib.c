#include "stdlib.h"
#include "string.h"
#include "syscall.h"

/*
 * Free-list malloc/free allocator.
 * Each allocation has a header: {size, in_use, next_free}.
 * Free list is maintained as a singly-linked list sorted by address.
 * First-fit search, coalesce adjacent free blocks on free().
 */

#define BLOCK_HEADER_SIZE 16
#define ALIGN 16
#define MIN_BLOCK_SIZE 32

static void *heap_start = NULL;
static void *heap_end = NULL;

struct block_header {
    size_t size;            /* Size of usable space (excluding header) */
    int in_use;             /* 1 = allocated, 0 = free */
    struct block_header *next; /* Next block in address order */
    struct block_header *next_free; /* Next free block in free list */
};

static struct block_header *free_list = NULL;

void *sbrk(intptr_t increment)
{
    if (heap_start == NULL) {
        heap_start = (void *)syscall1(SYS_BRK, 0);
        heap_end = heap_start;
    }

    void *old_brk = heap_end;
    if (increment == 0) return old_brk;

    uint64_t new_brk = (uint64_t)heap_end + increment;
    int64_t ret = syscall1(SYS_BRK, new_brk);

    if (ret == -1) return (void *)-1;

    heap_end = (void *)ret;
    return old_brk;
}

static struct block_header *find_free(size_t size)
{
    struct block_header *best = NULL;
    struct block_header *blk = free_list;

    while (blk) {
        if (blk->in_use == 0 && blk->size >= size) {
            if (!best || blk->size < best->size)
                best = blk;
            if (blk->size == size) break; /* Exact fit */
        }
        blk = blk->next_free;
    }
    return best;
}

void *malloc(size_t size)
{
    if (size == 0) return NULL;

    /* Align size */
    size = (size + ALIGN - 1) & ~(ALIGN - 1);
    if (size < MIN_BLOCK_SIZE) size = MIN_BLOCK_SIZE;

    /* Initialize heap on first use */
    if (heap_start == NULL) {
        /* Request initial 64KB heap */
        sbrk(65536);
    }

    /* Search free list for a suitable block */
    struct block_header *blk = find_free(size);
    if (blk) {
        /* Split if remainder is large enough */
        if (blk->size >= size + MIN_BLOCK_SIZE) {
            struct block_header *new_blk =
                (struct block_header *)((char *)blk + BLOCK_HEADER_SIZE + size);
            new_blk->size = blk->size - size - BLOCK_HEADER_SIZE;
            new_blk->in_use = 0;
            new_blk->next = blk->next;
            new_blk->next_free = blk->next_free;

            blk->size = size;
            blk->next = new_blk;

            /* Update free list */
            struct block_header **pp = &free_list;
            while (*pp && *pp != blk) pp = &(*pp)->next_free;
            *pp = new_blk;
        }

        blk->in_use = 1;
        return (char *)blk + BLOCK_HEADER_SIZE;
    }

    /* No free block found, extend heap */
    size_t total = BLOCK_HEADER_SIZE + size;
    blk = (struct block_header *)sbrk(total);
    if (blk == (void *)-1) return NULL;

    blk->size = size;
    blk->in_use = 1;
    blk->next = NULL;
    blk->next_free = NULL;

    /* Add to block chain */
    struct block_header *last = (struct block_header *)
        ((char *)heap_start);
    if (last != blk) {
        /* Find last block in chain */
        struct block_header *b = (struct block_header *)heap_start;
        while (b->next && (char *)b->next < (char *)blk)
            b = b->next;
        b->next = blk;
    }

    return (char *)blk + BLOCK_HEADER_SIZE;
}

static void add_to_free_list(struct block_header *blk)
{
    blk->in_use = 0;
    blk->next_free = free_list;
    free_list = blk;
}

static void remove_from_free_list(struct block_header *blk)
{
    struct block_header **pp = &free_list;
    while (*pp) {
        if (*pp == blk) {
            *pp = blk->next_free;
            return;
        }
        pp = &(*pp)->next_free;
    }
}

void free(void *ptr)
{
    if (!ptr) return;

    struct block_header *blk =
        (struct block_header *)((char *)ptr - BLOCK_HEADER_SIZE);

    blk->in_use = 0;
    add_to_free_list(blk);

    /* Coalesce with next block if free */
    if (blk->next && !blk->next->in_use) {
        blk->size += BLOCK_HEADER_SIZE + blk->next->size;
        remove_from_free_list(blk->next);
        blk->next = blk->next->next;
    }
}

void *calloc(size_t nmemb, size_t size)
{
    size_t total = nmemb * size;
    void *ptr = malloc(total);
    if (ptr) {
        /* Zero-fill */
        char *p = (char *)ptr;
        for (size_t i = 0; i < total; i++) p[i] = 0;
    }
    return ptr;
}

void *realloc(void *ptr, size_t size)
{
    if (!ptr) return malloc(size);
    if (size == 0) { free(ptr); return NULL; }

    struct block_header *blk =
        (struct block_header *)((char *)ptr - BLOCK_HEADER_SIZE);

    if (blk->size >= size) return ptr;

    void *new_ptr = malloc(size);
    if (new_ptr) {
        /* Copy old data */
        size_t old_size = blk->size;
        if (size < old_size) old_size = size;
        char *dst = (char *)new_ptr;
        char *src = (char *)ptr;
        for (size_t i = 0; i < old_size; i++) dst[i] = src[i];
        free(ptr);
    }
    return new_ptr;
}

void srand(unsigned int seed)
{
    static unsigned int state = 1;
    state = seed ? seed : 1;
}

int rand(void)
{
    static unsigned int state = 1;
    state = state * 1103515245u + 12345u;
    return (int)((state >> 16) & 0x7FFF);
}

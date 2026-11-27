/* RibOS 1.0 - kernel heap: a first-fit allocator with block coalescing. */
#include "kernel.h"

#define BLOCK_MAGIC 0x52494230   /* "RIB0" */

typedef struct block {
    uint32_t magic;
    uint32_t free;
    size_t   size;                /* payload size in bytes */
    struct block *next, *prev;
} __attribute__((aligned(16))) block_t;   /* 32 bytes: payloads stay 16-byte aligned */

static block_t *heap_head;
static size_t heap_total, heap_used;

void mm_init(uintptr_t start, uintptr_t end)
{
    start = ALIGN_UP(start, 16);
    heap_head = (block_t *)start;
    heap_head->magic = BLOCK_MAGIC;
    heap_head->size = end - start - sizeof(block_t);
    heap_head->next = heap_head->prev = NULL;
    heap_head->free = 1;
    heap_total = heap_head->size;
    heap_used = 0;
}

void *kmalloc(size_t size)
{
    if (!size)
        size = 1;
    size = ALIGN_UP(size, 16);
    uint32_t flags = irq_save();
    for (block_t *b = heap_head; b; b = b->next) {
        if (!b->free || b->size < size)
            continue;
        if (b->size >= size + sizeof(block_t) + 64) {
            block_t *n = (block_t *)((uint8_t *)(b + 1) + size);
            n->magic = BLOCK_MAGIC;
            n->size = b->size - size - sizeof(block_t);
            n->free = 1;
            n->next = b->next;
            n->prev = b;
            if (b->next)
                b->next->prev = n;
            b->next = n;
            b->size = size;
        }
        b->free = 0;
        heap_used += b->size + sizeof(block_t);
        irq_restore(flags);
        return b + 1;
    }
    irq_restore(flags);
    kprintf("kmalloc: out of memory (%u bytes)\n", (unsigned)size);
    return NULL;
}

void *kzalloc(size_t size)
{
    void *p = kmalloc(size);
    if (p)
        memset(p, 0, size);
    return p;
}

void kfree(void *p)
{
    if (!p)
        return;
    block_t *b = (block_t *)p - 1;
    if (b->magic != BLOCK_MAGIC || b->free) {
        kprintf("kfree: bad pointer %p\n", p);
        return;
    }
    uint32_t flags = irq_save();
    b->free = 1;
    heap_used -= b->size + sizeof(block_t);
    if (b->next && b->next->free) {
        block_t *n = b->next;
        b->size += n->size + sizeof(block_t);
        b->next = n->next;
        if (n->next)
            n->next->prev = b;
        n->magic = 0;
    }
    if (b->prev && b->prev->free) {
        block_t *pv = b->prev;
        pv->size += b->size + sizeof(block_t);
        pv->next = b->next;
        if (b->next)
            b->next->prev = pv;
        b->magic = 0;
    }
    irq_restore(flags);
}

void *krealloc(void *p, size_t size)
{
    if (!p)
        return kmalloc(size);
    block_t *b = (block_t *)p - 1;
    if (b->size >= size)
        return p;
    void *n = kmalloc(size);
    if (n) {
        memcpy(n, p, b->size);
        kfree(p);
    }
    return n;
}

void *kmalloc_aligned(size_t size, size_t align)
{
    uint8_t *p = kmalloc(size + align);
    if (!p)
        return NULL;
    return (void *)ALIGN_UP((uintptr_t)p, align);
}

char *kstrdup(const char *s)
{
    size_t n = strlen(s) + 1;
    char *d = kmalloc(n);
    if (d)
        memcpy(d, s, n);
    return d;
}

void mm_stats(size_t *total, size_t *used, uint32_t *blocks)
{
    uint32_t n = 0;
    for (block_t *b = heap_head; b; b = b->next)
        n++;
    if (total) *total = heap_total;
    if (used) *used = heap_used;
    if (blocks) *blocks = n;
}

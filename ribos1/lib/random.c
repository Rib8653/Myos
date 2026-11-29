/* RibOS - random numbers for keys. A SHA-256 pool stirred with the cycle
 * counter at every network packet, key press and mouse movement; each
 * request hashes the pool with a counter and the time. Without hardware
 * randomness this is only as unpredictable as those timings. */
#include "kernel.h"
#include "crypto.h"

static uint8_t pool[32];
static uint64_t counter;

void random_add(const void *data, size_t n)
{
    sha256_t s;
    uint64_t t = arch_cycles();
    sha256_init(&s);
    sha256_update(&s, pool, 32);
    sha256_update(&s, &t, sizeof t);
    sha256_update(&s, data, n);
    sha256_final(&s, pool);
}

void random_bytes(void *out, size_t n)
{
    uint8_t *p = out, block[32];
    while (n) {
        sha256_t s;
        uint64_t t = arch_cycles(), c = ++counter;
        uint32_t r = rand32(), ms = timer_ms();
        sha256_init(&s);
        sha256_update(&s, pool, 32);
        sha256_update(&s, &c, sizeof c);
        sha256_update(&s, &t, sizeof t);
        sha256_update(&s, &r, sizeof r);
        sha256_update(&s, &ms, sizeof ms);
        sha256_final(&s, block);
        size_t take = n < 32 ? n : 32;
        memcpy(p, block, take);
        p += take;
        n -= take;
        random_add(block, 32);              /* never hand out the same state twice */
    }
}

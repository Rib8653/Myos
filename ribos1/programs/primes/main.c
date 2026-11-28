/* Primes: counts the prime numbers below a limit (2 million unless you give
 * one) the slow way. It keeps the processor busy for a while, yet the rest
 * of RibOS stays responsive: programs only get short turns. */
#include "ribos.h"

static bool is_prime(unsigned n)
{
    if (n < 2)
        return false;
    if (n % 2 == 0)
        return n == 2;
    for (unsigned d = 3; d * d <= n; d += 2)
        if (n % d == 0)
            return false;
    return true;
}

int main(int argc, char **argv)
{
    unsigned limit = argc > 1 ? (unsigned)atoi(argv[1]) : 2000000;
    if (limit < 10)
        limit = 10;
    printf("Counting the primes below %u...\n", limit);
    unsigned start = time_ms(), count = 0, last = 0;
    for (unsigned n = 0; n < limit; n++) {
        if (is_prime(n)) {
            count++;
            last = n;
        }
        if (n && n % (limit / 10) == 0)
            printf("  %3u%%  %u primes so far\n", n / (limit / 100), count);
    }
    unsigned ms = time_ms() - start;
    printf("There are %u primes below %u; the largest is %u.\n", count, limit, last);
    printf("That took %u.%03u seconds.\n", ms / 1000, ms % 1000);
    return 0;
}

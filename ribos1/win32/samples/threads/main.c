/* Threads: four threads count the primes below 200000 together, each taking
 * the next block of numbers from a shared counter. They add their counts
 * under a critical section, count finished blocks with
 * InterlockedIncrement, and the main thread waits for all of them with
 * WaitForMultipleObjects. An event tells them to start at the same moment,
 * and a semaphore lets only two of them print at a time. The answer is
 * checked against counting on one thread. */
#include <windows.h>
#include <stdio.h>

#define LIMIT   200000
#define BLOCK   5000
#define THREADS 4

static CRITICAL_SECTION lock;
static HANDLE go, printing;
static volatile LONG next_block, blocks_done;
static long total;
static long per_thread[THREADS];

static int is_prime(long n)
{
    if (n < 2)
        return 0;
    for (long d = 2; d * d <= n; d++)
        if (n % d == 0)
            return 0;
    return 1;
}

static DWORD WINAPI worker(LPVOID arg)
{
    int me = (int)(INT_PTR)arg;
    WaitForSingleObject(go, INFINITE);              /* everyone starts together */
    for (;;) {
        long b = InterlockedIncrement(&next_block) - 1;
        long lo = b * BLOCK;
        if (lo >= LIMIT)
            break;
        long n = 0;
        for (long i = lo; i < lo + BLOCK && i < LIMIT; i++)
            n += is_prime(i);
        EnterCriticalSection(&lock);
        total += n;
        per_thread[me] += n;
        LeaveCriticalSection(&lock);
        InterlockedIncrement(&blocks_done);
    }
    WaitForSingleObject(printing, INFINITE);        /* two at a time */
    printf("  thread %d (id %lu) found %ld primes\n", me + 1, GetCurrentThreadId(), per_thread[me]);
    ReleaseSemaphore(printing, 1, NULL);
    return 100 + me;
}

int main(void)
{
    printf("Counting the primes below %d with %d threads...\n", LIMIT, THREADS);
    InitializeCriticalSection(&lock);
    go = CreateEventA(NULL, TRUE, FALSE, NULL);
    printing = CreateSemaphoreA(NULL, 2, 2, NULL);
    HANDLE h[THREADS];
    DWORD start = GetTickCount();
    for (int i = 0; i < THREADS; i++) {
        h[i] = CreateThread(NULL, 0, worker, (LPVOID)(INT_PTR)i, 0, NULL);
        if (!h[i]) {
            printf("CreateThread failed (error %lu)\n", GetLastError());
            return 1;
        }
    }
    SetEvent(go);
    DWORD r = WaitForMultipleObjects(THREADS, h, TRUE, 60000);
    DWORD took = GetTickCount() - start;
    if (r != WAIT_OBJECT_0) {
        printf("The threads did not finish (wait result %lu)\n", r);
        return 1;
    }
    int codes_ok = 1;
    for (int i = 0; i < THREADS; i++) {
        DWORD code;
        GetExitCodeThread(h[i], &code);
        codes_ok &= code == (DWORD)(100 + i);
        CloseHandle(h[i]);
    }
    long check = 0;
    for (long i = 0; i < LIMIT; i++)
        check += is_prime(i);
    printf("Total: %ld primes in %lu ms, %ld blocks.\n", total, took, (long)blocks_done);
    printf("One thread counts %ld: %s. Exit codes %s.\n", check, check == total ? "the same" : "DIFFERENT",
           codes_ok ? "right" : "WRONG");
    DeleteCriticalSection(&lock);
    return check == total && codes_ok ? 0 : 1;
}

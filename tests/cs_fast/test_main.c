/* Drives the real guest critical-section code (src/kernel/kernel_rtl.c over
 * src/platform/win32_compat.c) on host threads. Run once with
 * RECOMP_CS_FAST=1 and once without; both runs must pass every check. */
#include "kernel.h"
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The globals kernel_rtl.c reads; nothing here touches guest memory. */
ptrdiff_t g_xbox_mem_offset;
uint32_t g_xbox_code_lo, g_xbox_code_hi;
__thread uint32_t g_esp;
__thread uint32_t g_xbox_kernel_caller;
void xbox_log(int level, const char *subsystem, const char *fmt, ...)
{ (void)level; (void)subsystem; (void)fmt; }

static int failures;
#define CHECK(cond, what) do { if (cond) printf("  ok   %s\n", what); \
    else { printf("  FAIL %s\n", what); failures++; } } while (0)

/* Guest sections are only keys to the shadow table, so plain zeroed
 * 20-byte blocks stand in for them, aligned as the title's are. */
typedef struct { uint32_t w[5]; } GuestCS;

#define SECTIONS 512
static GuestCS g_sec[SECTIONS] __attribute__((aligned(16)));
static long g_count[SECTIONS];         /* guarded only by g_sec[i] */

static PRTL_CRITICAL_SECTION sec(int i) { return (PRTL_CRITICAL_SECTION)&g_sec[i]; }

static GuestCS g_held;
static volatile int g_other_try;
static void *try_from_other(void *arg)
{
    (void)arg;
    g_other_try = xbox_cs_try_enter((PRTL_CRITICAL_SECTION)&g_held);
    if (g_other_try) xbox_RtlLeaveCriticalSection((PRTL_CRITICAL_SECTION)&g_held);
    return NULL;
}

#define THREADS 6
#define ROUNDS 200000
static void *hammer(void *arg)
{
    unsigned seed = (unsigned)(uintptr_t)arg * 2654435761u + 1u;
    int r;
    for (r = 0; r < ROUNDS; r++) {
        int i;
        seed = seed * 1103515245u + 12345u;
        /* Later rounds reach sections no thread has used yet, so lookups
         * race inserts into the shadow table the whole run. */
        i = (int)((seed >> 8) % (unsigned)(64 + (r * (SECTIONS - 64)) / ROUNDS));
        /* Half the takes go through the try-first path the dispatcher uses
         * under cs_fast, half through the blocking Enter. */
        if ((seed & 0x10000u) == 0 || !xbox_cs_try_enter(sec(i)))
            xbox_RtlEnterCriticalSection(sec(i));
        g_count[i]++;                   /* torn if two threads are inside */
        if (seed & 0x20000u) {          /* and sometimes recursively */
            if (!xbox_cs_try_enter(sec(i))) { failures++; }
            g_count[i]++;
            xbox_RtlLeaveCriticalSection(sec(i));
        }
        xbox_RtlLeaveCriticalSection(sec(i));
    }
    return NULL;
}
static long g_expected_per_thread[THREADS];

int main(void)
{
    pthread_t t[THREADS];
    long total = 0, expect = 0;
    int i;
    printf("cs_fast: RECOMP_CS_FAST=%s, fast path %s\n",
           getenv("RECOMP_CS_FAST") ? getenv("RECOMP_CS_FAST") : "(unset)",
           xbox_cs_fast_on() ? "on" : "off");

    /* A free section is taken by a try; a held one is not, from another
     * thread; the owner can take it again (critical sections recurse). */
    CHECK(xbox_cs_try_enter((PRTL_CRITICAL_SECTION)&g_held) == 1,
          "a free section is taken by a try");
    CHECK(xbox_cs_try_enter((PRTL_CRITICAL_SECTION)&g_held) == 1,
          "its owner takes it again (recursion)");
    pthread_create(&t[0], NULL, try_from_other, NULL);
    pthread_join(t[0], NULL);
    CHECK(g_other_try == 0, "another thread's try fails while it is held");
    xbox_RtlLeaveCriticalSection((PRTL_CRITICAL_SECTION)&g_held);
    pthread_create(&t[0], NULL, try_from_other, NULL);
    pthread_join(t[0], NULL);
    CHECK(g_other_try == 0, "still held after one of two releases");
    xbox_RtlLeaveCriticalSection((PRTL_CRITICAL_SECTION)&g_held);
    pthread_create(&t[0], NULL, try_from_other, NULL);
    pthread_join(t[0], NULL);
    CHECK(g_other_try == 1, "free again after both releases");

    CHECK(xbox_cs_try_enter(NULL) == 1, "a null section is a no-op, as Enter treats it");

    /* Mutual exclusion under load, with the table filling as it goes. Each
     * round adds 1, or 2 when it recursed; count that per thread from the
     * same seed sequence so the expected total is exact. */
    for (i = 0; i < THREADS; i++) {
        unsigned seed = (unsigned)(uintptr_t)(i + 1) * 2654435761u + 1u;
        int r; long n = 0;
        for (r = 0; r < ROUNDS; r++) {
            seed = seed * 1103515245u + 12345u;
            n += (seed & 0x20000u) ? 2 : 1;
        }
        g_expected_per_thread[i] = n;
        expect += n;
    }
    for (i = 0; i < THREADS; i++)
        pthread_create(&t[i], NULL, hammer, (void *)(uintptr_t)(i + 1));
    for (i = 0; i < THREADS; i++)
        pthread_join(t[i], NULL);
    for (i = 0; i < SECTIONS; i++) total += g_count[i];
    printf("  %d threads x %d rounds: %ld increments, %ld expected\n",
           THREADS, ROUNDS, total, expect);
    CHECK(total == expect, "no increment lost: each section kept its threads apart");

    printf(failures ? "cs_fast: %d FAILED\n" : "cs_fast: all passed%.0d\n", failures);
    return failures ? 1 : 0;
}

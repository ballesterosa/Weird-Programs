#define _POSIX_C_SOURCE 199309L  // clock_gettime
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <x86intrin.h>

static uint8_t buf[4096 * 4];

// same measurement sequence as WM::inCache, so the threshold matches it
static inline uint64_t probe(uint8_t* ptr) {
  uint64_t clk;
  asm volatile (
    "rdtscp\n\t"
    "shl $32, %%rdx\n\t"
    "mov %%rdx, %%rsi\n\t"
    "or %%eax, %%esi\n\t"
    "mov %1, %%al\n\t"
    "rdtscp\n\t"
    "shl $32, %%rdx\n\t"
    "or %%eax, %%edx\n\t"
    "sub %%rsi, %%rdx\n\t"
    "mov %%rdx, %0\n\t"
    : "=r" (clk)
    : "m" (ptr[0])
    : "rcx", "rdx", "rsi", "eax"
  );
  return clk;
}

// Busy-spin for `ms` milliseconds so the core reaches the frequency it would have under load (not idle).
// rdtscp ticks at a fixed rate, so a miss measured on an idle, clocked-down
// core looks much slower than the same miss inside a running weird program, 
// and a threshold calibrated idle classifies loaded misses as hits.
static void warmup(long ms) {
  struct timespec a, b;
  clock_gettime(CLOCK_MONOTONIC, &a);
  do {
    for (volatile int i = 0; i < 100000; i++);
    clock_gettime(CLOCK_MONOTONIC, &b);
  } while ((b.tv_sec - a.tv_sec) * 1000 + (b.tv_nsec - a.tv_nsec) / 1000000 < ms);
}

int main(int argc, char** argv) {
  long n = argc > 1 ? atol(argv[1]) : 200000;
  long warmupMs = argc > 2 ? atol(argv[2]) : 2000;
  warmup(warmupMs);
  uint8_t* p = buf + 4096 + 64;
  *p = 1;
  for (int i = 0; i < 10000; i++) probe(p);  // warm up

  for (long i = 0; i < n; i++) {
    *(volatile uint8_t*)p;
    _mm_mfence(); _mm_lfence();
    uint64_t hit = probe(p);
    _mm_clflush(p);
    _mm_mfence(); _mm_lfence();
    uint64_t miss = probe(p);
    printf("%lu %lu\n", hit, miss);
  }
  return 0;
}

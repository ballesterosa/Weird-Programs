#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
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

int main(int argc, char** argv) {
  long n = argc > 1 ? atol(argv[1]) : 200000;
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

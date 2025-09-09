#include <stdio.h>
#include <stdint.h>
#include <math.h>
#include <argp.h>
#include <time.h>
#include <vector>
#include <x86intrin.h>
#include "WeirdMachine.h"

/* Config */
const bool verbose = false;
unsigned tot_trials = 100000;

uint16_t delays[4096];

// compile with clang -O1 -fno-inline-functions -S -emit-llvm -o test.ll test.cpp

uint64_t time_elasped(struct timespec *begin, struct timespec *end)
{
  int64_t output = end->tv_sec - begin->tv_sec;
  output *= 1000000000;
  output += end->tv_nsec - begin->tv_nsec;
  return output;
}

int xor128(int dependency)
{
  uint8_t slow = delays[delays[WM::longDelay(dependency, 35)] + 3072];

  // transient execution starts
  WM::createWindow(((char*)&&end) + slow);
  // read from jmpreg
  uint64_t delay = delays[delays[slow + 2048] + 1024];
  uint64_t val0, val1;
  asm volatile(
    WR_READ_INIT(target)
    // (0, 1, 2, 3) ^ (8, 9, 10, 11) -> (16, 17, 18, 19)
    WR_READ_4(0, 1, 2, 3)
    "mov %%rax, %%rcx\n"
    WR_READ_4(8, 9, 10, 11)
    "xor %%rax, %%rcx\n"
    "mov %%rcx, %[val0]\n"
    // (4, 5, 6, 7) ^ (12, 13, 14, 15) -> (20, 21, 22, 23)
    WR_READ_4(4, 5, 6, 7)
    "mov %%rax, %%rcx\n"
    WR_READ_4(12, 13, 14, 15)
    "xor %%rax, %%rcx\n"
    "mov %%rcx, %[val1]\n"
    : [val0]"=r"(val0), [val1]"=r"(val1)
    : [target]"r"(delay)
    : "rax", "rbx", "rcx"
  );

  uint8_t* tblPtr = (uint8_t*)decode_table;
  WR_WRITE(19, tblPtr + (val0 & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(18, tblPtr + ((val0 >> 16) & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(17, tblPtr + ((val0 >> 32) & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(16, tblPtr + ((val0 >> 48) & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(23, tblPtr + (val1 & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(22, tblPtr + ((val1 >> 16) & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(21, tblPtr + ((val1 >> 32) & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(20, tblPtr + ((val1 >> 48) & 0xFFFF) * TBL_STRIDE);
  WM::nopDelay(65536);

  // transient execution ends
  end: asm volatile("nop");
  return slow;
}

int xor64(int dependency, uint64_t mask) {
  uint8_t slow = delays[delays[WM::longDelay(dependency, 35)] + 3072];

  // transient execution starts
  WM::createWindow(((char*)&&end) + slow);
  // read from jmpreg
  uint64_t delay = delays[delays[slow + 2048] + 1024];
  uint64_t val;
  asm volatile(
    WR_READ_INIT(target)
    WR_READ_4(3, 2, 1, 0)
    "mov %%rax, %[val]\n"
    : [val]"=r"(val)
    : [target]"r"(delay)
    : "rax", "rbx"
  );

  uint64_t output = val ^ mask;
  uint8_t* tblPtr = (uint8_t*)decode_table;
  WR_WRITE(0, tblPtr + (output & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(1, tblPtr + ((output >> 16) & 0xFFFF) * TBL_STRIDE);
  WM::nopDelay(4);
  WR_WRITE(2, tblPtr + ((output >> 32) & 0xFFFF) * TBL_STRIDE);
  WR_WRITE(3, tblPtr + ((output >> 48) & 0xFFFF) * TBL_STRIDE);
  WM::nopDelay(65536);

  end: asm volatile("nop");
  return slow;
}

// write to one WR and read the value
unsigned test_basic_read(unsigned in) {
  unsigned result, output = 0, error;
  int input = rand() & 0xFFFF;
  unsigned got = WM::write(0, input);
  WM::nopDelay(512);

  // read after write has returned
  output = WM::read(0 + WM::longDelay(got, 2), 7);
  error = output >> 16;
  output &= 0xFFFF;
  if (verbose) {
    printf("Input: %x, Output: %x, Error: %x\n", input, output, error);
  }
  result = (error > 0) << 1;
  result |= input != output;
  return result;
}

// write to multiple WRs and read from a randomly selected WR
unsigned test_random_read(unsigned in) {
  const int totalSize = 1024;
  unsigned result, output = 0, error, got;
  uint16_t idx[totalSize], vals[totalSize];
  for (int i = 0; i < totalSize; i++) {
    vals[i] = rand() & 0xFFFF;
    idx[i] = i;
  }
  for (int i = 0; i < totalSize; i++) {
    int j = i + rand() % (totalSize - i);
    uint16_t tmp = idx[i];
    idx[i] = idx[j];
    idx[j] = tmp;
    got = WM::write(idx[i], vals[idx[i]]);
  }

  // read after write has returned
  int readIdx = WM::longDelay(got, 3) + rand() % totalSize;
  output = WM::read(readIdx, 7);
  error = output >> 16;
  output &= 0xFFFF;
  if (verbose) {
    printf(
      "Idx: %d, Input: %d, Output: %d, Error: %x\n",
      readIdx, vals[readIdx], output, error
    );
  }
  result = (error > 0) << 1;
  result |= vals[readIdx] != output;
  return result;
}

// XOR with two 128-bit inputs
unsigned test_xor_128(unsigned in) {
  const int totalSize = 16;
  unsigned result, output = 0, error, got;
  uint16_t idx[totalSize], vals[totalSize], expected;

  _mm_clflush(&delays[0]);
  _mm_clflush(&delays[1024]);
  _mm_clflush(&delays[2048]);
  _mm_clflush(&delays[3072]);
  for (int i = 0; i < totalSize; i++) {
    vals[i] = rand() & 0xFFFF;
    got = WM::write(i, vals[i]);
  }
  WM::nopDelay(16384);
  WM::fence();

  // read after write has returned
  WM::randHistory();
  got = WM::longDelay(got, 3);
  got = xor128(got);
  WM::nopDelay(65536);
  WM::fence();

  int readIdx = WM::longDelay(got, 2) + rand() % 8;
  expected = vals[readIdx] ^ vals[readIdx + 8];
  output = WM::read(readIdx + 16, 7);
  error = output >> 16;
  output &= 0xFFFF;
  if (verbose) {
    printf(
      "Idx: %d, Input: %d, Output: %d, Error: %x\n",
      readIdx, expected, output, error
    );
  }
  result = (error > 0) << 1;
  result |= (expected) != output;
  return result;
}

// read and write to the same WR
unsigned test_rw(unsigned in) {
  const int totalSize = 4;
  const uint64_t mask = 0xDEADDEADDEADDEAD;
  const uint64_t mask2 = 0XBEEFBEEFBEEFBEEF;
  uint16_t vals[totalSize];
  unsigned result, output = 0, error, got;

  _mm_clflush(&delays[0]);
  _mm_clflush(&delays[1024]);
  _mm_clflush(&delays[2048]);
  _mm_clflush(&delays[3072]);
  for (int i = 0; i < totalSize; i++) {
    vals[i] = rand() & 0xFFFF;
    got = WM::write(i, vals[i]);
  }
  WM::nopDelay(65536);
  WM::fence();

  // read after write has returned
  got = WM::randHistory();
  got = WM::longDelay(got, 3);
  got = xor64(got, mask);

  WM::fence();
  _mm_clflush(&delays[0]);
  _mm_clflush(&delays[1024]);
  _mm_clflush(&delays[2048]);
  _mm_clflush(&delays[3072]);
  WM::fence();

  got = WM::randHistory();
  got += WM::longDelay(got, 30);
  WM::nopDelay(16384);
  got = xor64(got, mask2);

  WM::nopDelay(65536);
  WM::fence();

  int readIdx = WM::longDelay(got, 2) + rand() % 4;
  uint16_t expected = vals[readIdx] ^ mask ^ mask2;
  output = WM::read(readIdx, 7);
  error = output >> 16;
  output &= 0xFFFF;
  if (verbose) {
    printf("Expected: %x, Output: %x, Error: %x\n", expected, output, error);
  }
  result = (error > 0) << 1;
  result |= expected != output;
  return result;
}

/* Test the accuracy and time usage of a gate */
void test_acc(
  const char *name,
  unsigned input_size,
  unsigned (*gate_fn)(unsigned))
{
  const unsigned in_space = 1 << input_size;
  unsigned tot_correct_counts = 0, tot_detected_counts = 0, tot_error_counts = 0;
  unsigned all0_errors = 0, all1_errors = 0;
  struct timespec ts_start;
  struct timespec ts_end;
  clock_gettime(CLOCK_MONOTONIC, &ts_start);

  for (unsigned seed = 0; seed < tot_trials; seed++)
  {
    unsigned result = gate_fn(rand());

    if (result == 0)
    {
      ++tot_correct_counts;
    }
    else if (result & 2)
    {
      ++tot_detected_counts;
    }
    else
    {
      ++tot_error_counts;
    }
  }

  clock_gettime(CLOCK_MONOTONIC, &ts_end);
  uint64_t tot_ns = time_elasped(&ts_start, &ts_end);

  printf("=== %s gate ===\n", name);
  printf("Accuracy: %.5f%%, ", (double)tot_correct_counts / tot_trials * 100);
  printf("Error detected: %.5f%%, ", (double)tot_detected_counts / tot_trials * 100);
  printf("Undetected error: %.5f%%\n", (double)tot_error_counts / tot_trials * 100);
  uint64_t time_per_run = tot_ns / tot_trials;
  printf("Time usage: %lu.%lu (us)\n", time_per_run / 1000, time_per_run % 1000);
  printf("over %d iterations.\n", tot_trials);
}

/* Arguments */
static char doc[] = "Test the accuracy and run time of weird machines.";
static char args_doc[] = "";
static struct argp_option options[] = {
  {"verbose", 'v', 0, 0, "Produce verbose output"},
  {"trial", 't', "TRIAL", 0, "Number of trials (default: 100000)."},
  {0}
};
static error_t parse_opt(int key, char *arg, struct argp_state *state)
{
  switch (key)
  {
  // case 'v': verbose = true; break;
  case 't':
    tot_trials = atoi(arg);
    break;
  case ARGP_KEY_ARG:
    return 0;
  default:
    return ARGP_ERR_UNKNOWN;
  }
  return 0;
}
static struct argp argp = {options, parse_opt, args_doc, doc, 0, 0, 0};

int main(int argc, char *argv[])
{
  argp_parse(&argp, argc, argv, 0, 0, 0);
  srand(time(NULL));
  WM::init();

  test_acc("basic read", 4, test_basic_read);
  test_acc("random read", 4, test_random_read);
  test_acc("xor 128", 4, test_xor_128);
  test_acc("read write", 4, test_rw);

  WM::cleanup();
}

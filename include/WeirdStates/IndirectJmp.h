//========================================================================
// FILE:
//    IndirectJmp.h
//
// DESCRIPTION:
//    Store data using indirect jumps (BTB in the microarchitecture).
//
// License: MIT
//========================================================================
#ifndef INDIRECT_JMP_H
#define INDIRECT_JMP_H

#include <cstdint>

#define ALIGN 32
#define TBL_STRIDE 5
#define REG_COUNT 16384

extern uint8_t* jmpreg;
extern uint8_t* decodeTbl;
extern uint8_t* slotOf[REG_COUNT];  // stub address of each logical register
extern unsigned slotNext;
extern uint8_t* ringBase;           // stubs of the current lap (nullptr: jmpreg0)
extern bool freshLaps;
void jmpreg0();
void decode_table();

/* low-level read and write macros */
// clear rax and add the target to bl
#define WR_READ_INIT(target) "xor %%rax, %%rax\nmov %[" #target "], %%rbx\n"

// read a WR: call through its current slot, slotOf[id]. The macros read slotOf without
// telling the compiler, so slots must be assigned (write() or newSlot()) before a call
// to an out-of-line function such as WM::createWindow(), which forces the stores out.
#define WR_READ(id) "call *slotOf+" #id "*8(%%rip)\n"

// read 2 WRs and put the results in eax
#define WR_READ_2(id1, id2) WR_READ(id1) "shl $16, %%rax\n" WR_READ(id2)

// read 4 WRs and put the results in rax
#define WR_READ_4(id1, id2, id3, id4) \
  WR_READ_2(id1, id2) \
  "shl $16, %%rax\n" \
  WR_READ_2(id3, id4)

// write `val` to WR through a slot pointer from WM::slotPtr()
#define WR_WRITE_PTR(ptr, val) asm volatile( \
  "mov %[target], %%rbx\n" \
  "call *%[reg]\n" \
  :: [target]"r"(val), [reg]"r"(ptr) \
  : "rax", "rbx")

// write `val` to WR (`id` is static)
#define WR_WRITE(id, val) asm volatile( \
  "mov %[target], %%rbx\n" \
  "call *slotOf+" #id "*8(%%rip)\n" \
  :: [target]"r"(val) \
  : "rax", "rbx")

namespace WM {
  int randHistory();
  int setHistory(int);
  void allocate();
  void deallocate();
  unsigned read(uint16_t regId, int retry = 1);
  unsigned decoder(uint16_t regId);
  unsigned btbToCache(uint16_t regId);
  unsigned jumpH(uint8_t* regPtr, uint8_t* tblPtr);
  void nextLap();

  // each write takes the next slot in a ring larger than the BTB, so the slot's
  // stale entry has been evicted and the new target is predicted
  // Zen 4 predicts a jump that has only had one target from its BTB entry, whatever
  // the branch history. Once a jump has had a second target, it is predicted by its
  // address and recent branch history, falling back to its first target on a miss.
  // A transient read reaches the stub through different branches than the write, so a
  // reused slot reads stale. A fresh slot only ever has the one target written to it.
  inline uint8_t* newSlot(uint16_t regId) {
    unsigned k = slotNext++ % REG_COUNT;
    if (k == 0 && freshLaps) nextLap();
    return slotOf[regId] = (ringBase ? ringBase : (uint8_t*)jmpreg0) + k * ALIGN;
  }

  // a reused stub address can stay stuck on an old target on Zen 4, which breaks a
  // program that runs for many laps: with fresh laps on, every lap of the ring is a
  // new copy of the stubs at a never-used virtual address (laps 16 back are unmapped
  // once no register's current slot is in them).
  inline void setFreshLaps(bool on) { freshLaps = on; }

  inline uint8_t* slotPtr(uint16_t regId) {
    return slotOf[regId] ? slotOf[regId] : (uint8_t*)jmpreg0;
  }

  // read WR in transient execution
  // the value of `delayed` should NOT be ready before transient execution ends
  inline unsigned readTransient(uint16_t regId, uint16_t delayed) {
    uint8_t* regPtr = slotPtr(regId);
    uint8_t* tblPtr = (uint8_t*)nullptr + delayed;
    return jumpH(regPtr, tblPtr);
  }

  // write `val` to WR (`regId` can be dynamic)
  inline unsigned write(uint16_t regId, uint16_t val) {
    uint8_t* regPtr = newSlot(regId);
    uint8_t* tblPtr = (uint8_t*)decode_table + val * TBL_STRIDE;
    return jumpH(regPtr, tblPtr);
  }
}

#endif

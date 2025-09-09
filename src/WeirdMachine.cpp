//========================================================================
// FILE:
//    WeirdMachine.cpp
//
// DESCRIPTION:
//    The main or global functions of the library.
//
// License: MIT
//========================================================================
#include "WeirdMachine.h"

namespace WM {
    void init() {
        allocate();
    }

    void cleanup() {
        deallocate();
    }
}

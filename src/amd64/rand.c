#include "amd64/intrinsics.h"
#include "types.h"
u64 rand() {
    return rdtsc();
}
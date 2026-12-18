// libsm64's malloc and free (CMakeLists.txt renames them to these): a heap in this module's own memory, so that its data
// outlives the stage whose heap is current. The sound thread uses it too, so every call takes a lock.
#include "hk/mem/ExpHeap.h"
#include "game.h"

#include <cstring>

namespace {
    constexpr size_t cHeapSize = 0xE00000;      // ~3.6 MB for good, plus the 8 MB ROM while it starts
    alignas(0x1000) uint8_t sArena[cHeapSize];
    hk::mem::ExpHeap sHeap;
    bool sHeapReady;
    alignas(16) uint8_t sMutex[0x40];           // nn::os::MutexType

    struct Lock {
        Lock() {
            if (!sHeapReady) {                  // the first allocation is before there is a sound thread
                nn_InitializeMutex(sMutex, true, 0);
                sHeap.initialize(sArena, cHeapSize);
                sHeapReady = true;
            }
            nn_LockMutex(sMutex);
        }
        ~Lock() { nn_UnlockMutex(sMutex); }
    };
}

extern "C" {
void* sm64_malloc(size_t size) {
    Lock lock;
    return sHeap.allocate(size ? size : 1, 16);
}
void* sm64_calloc(size_t count, size_t size) {
    size_t total = count * size;
    if (size && total / size != count)
        return nullptr;
    void* p = sm64_malloc(total);
    if (p)
        memset(p, 0, total);
    return p;
}
void sm64_free(void* p) {
    if (!p)                                     // the heap would take it for a block
        return;
    Lock lock;
    sHeap.free(p);
}
void* sm64_realloc(void* p, size_t size) {
    if (!p)
        return sm64_malloc(size);
    if (!size) {
        sm64_free(p);
        return nullptr;
    }
    size_t old;
    {
        Lock lock;
        old = hk::mem::ExpHeap::getAllocationSize(p);
    }
    if (old >= size)
        return p;
    void* to = sm64_malloc(size);
    if (to) {
        memcpy(to, p, old);
        sm64_free(p);
    }
    return to;
}
}

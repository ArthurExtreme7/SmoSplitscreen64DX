// The system's functions for files and folders
#pragma once

#include <hk/types.h>

#define NN(MANGLED) asm(#MANGLED)
struct NnFile { u64 handle; };
struct NnDirectory { u64 handle; };
struct NnEntry {
    char name[0x304];
    u8 type;                                // 0: a folder
    s64 size;
};
static_assert(sizeof(NnEntry) == 0x310);
extern "C" {
u32 nnOpen(NnFile* out, const char* path, int mode) NN(_ZN2nn2fs8OpenFileEPNS0_10FileHandleEPKci);     // mode 1: read
u32 nnGetSize(s64* out, NnFile file) NN(_ZN2nn2fs11GetFileSizeEPlNS0_10FileHandleE);
u32 nnRead(NnFile file, s64 at, void* to, size length) NN(_ZN2nn2fs8ReadFileENS0_10FileHandleElPvm);
void nnClose(NnFile file) NN(_ZN2nn2fs9CloseFileENS0_10FileHandleE);
u32 nnOpenDirectory(NnDirectory* out, const char* path, int mode) NN(_ZN2nn2fs13OpenDirectoryEPNS0_15DirectoryHandleEPKci);
u32 nnReadDirectory(s64* num, NnEntry* out, NnDirectory directory, s64 max) NN(_ZN2nn2fs13ReadDirectoryEPlPNS0_14DirectoryEntryENS0_15DirectoryHandleEl);
void nnCloseDirectory(NnDirectory directory) NN(_ZN2nn2fs14CloseDirectoryENS0_15DirectoryHandleE);
}

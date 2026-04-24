#ifndef RLIB_OS_FILE_H
#define RLIB_OS_FILE_H

#include "RLib/RLib.h"

namespace riscos {
namespace OS {

enum Find {
    Find_ReadFile     = 0x40,
    Find_CreateFile   = 0x80,
    Find_ReadWrite    = 0xc0
};

// Calls OS_Find with OSFind_ReadFile (OS::Find::ReadFile).
MyError openFile(const char* filename, FileHandle& file);

// Calls OS_Find with r0=0.
MyError closeFile(FileHandle file);

MyError bget(FileHandle file, char& c, bool& eof);

} } // namespace riscos::OS

#endif

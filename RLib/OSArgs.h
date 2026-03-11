
// Writes an open file's extent. Uses 32-bit file handle.
//
// In:      r1 - file
//          r2 - ext
//
// Calls SWI OS_Args (0x9) with R0 = 3

static Error* xsetExtW(FileHandle file, int ext);


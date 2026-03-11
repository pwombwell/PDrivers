#ifndef RLIB_FILESWITCH_H
#define RLIB_FILESWITCH_H

#include "RLib.h"

class FileSwitch {
public:

static Error* xosBGet(FileHandle file, char& c, unsigned int& psrOut);
static Error* xbget(FileHandle file, uint8_t& byteOut, bool& eofOut);

};

#endif

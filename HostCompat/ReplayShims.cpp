#include "Core/PDriver.h"

#include "Core/OS.h"

#include "RLib/OSGBPB.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static _kernel_oserror g_replayError;

// TODO(capture-replay): keep host shims here as replay coverage expands.
// Upcoming work is sprite/JPEG-oriented SWI shims backed by captured assets.

static _kernel_oserror* makePosixError(const char* where)
{
    g_replayError.errnum = errno;
    snprintf(g_replayError.errmess,
             sizeof(g_replayError.errmess),
             "%s failed: %s",
             where,
             strerror(errno));
    return &g_replayError;
}

_kernel_oserror* rma_claim(size_t size, void*& block)
{
    if (size == 0u)
        size = 1u;

    block = malloc(size);
    if (block == nullptr)
        return makePosixError("malloc");

    return nullptr;
}

_kernel_oserror* rma_free(const void* block)
{
    free((void*)block);
    return nullptr;
}

_kernel_oserror* OSGBPB::xwrite(FileHandle file, const void* data, int size, int& unwritten)
{
    // Capture backend currently writes line traces to the active output
    // handle. Asset dumping will likely use additional files here too.
    if (size <= 0 || data == nullptr) {
        unwritten = 0;
        return nullptr;
    }

    int fd = file;
    if (fd <= 0)
        fd = STDOUT_FILENO;

    ssize_t wrote = write(fd, data, (size_t)size);
    if (wrote < 0) {
        unwritten = size;
        return makePosixError("write");
    }

    unwritten = size - (int)wrote;
    return nullptr;
}

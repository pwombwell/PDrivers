#include "kernel.h"

#include "Core/PDriver.h"

#include "Core/JobManager.h"
#include "Core/OS.h"
#include "Core/PDriverInfo.h"
#include "Core/Workspace.h"

#include "RLib/Constants/Sprite.h"
#include "RLibX/OSGBPB.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static _kernel_oserror g_replayError;

static bool replayDebugEnabled()
{
    static int s_enabled = -1;
    if (s_enabled < 0)
        s_enabled = getenv("PDRIVER_REPLAY_DEBUG") != nullptr ? 1 : 0;

    return s_enabled != 0;
}

// TODO(capture-replay): keep host shims here as replay coverage expands.
// Upcoming work is sprite/JPEG-oriented SWI shims backed by captured assets.

namespace riscos {

MyError MyError::OOM()
{
    static const OS::ErrorBlock<sizeof("OutOfMem")> error = {0, "OutOfMem"};
    return error;
}

} // namespace riscos

CoreWS& CoreWS::instance()
{
    return PDriverWS::instance();
}

PDriverWS& CoreWS::toPDriverWS()
{
    return (PDriverWS&)*this;
}

const PDriverWS& CoreWS::toPDriverWS() const
{
    return (const PDriverWS&)*this;
}

void debugLogv(const char* fmt, va_list ap)
{
    if (!replayDebugEnabled())
        return;

    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
}

void debugLog(const char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    debugLogv(fmt, ap);
    va_end(ap);
}

static char* duplicateCtrlString(const char* name)
{
    if (name == nullptr)
        return nullptr;

    size_t len = 0;
    while ((uint8_t)name[len] >= 32)
        len++;

    char* copy = (char*)malloc(len + 1);
    if (copy == nullptr)
        return nullptr;

    memcpy(copy, name, len);
    copy[len] = '\0';
    return copy;
}

PDriverInfo::PDriverInfo(const PDriverInfo& rhs)
    : m_pixelResX(rhs.m_pixelResX)
    , m_pixelResY(rhs.m_pixelResY)
    , m_features(rhs.m_features)
    , m_printerName(duplicateCtrlString(rhs.m_printerName))
    , m_htoneResX(rhs.m_htoneResX)
    , m_htoneResY(rhs.m_htoneResY)
    , m_printer(rhs.m_printer)
{
}

PDriverInfo::~PDriverInfo()
{
    free(m_printerName);
}

PDriverInfo& PDriverInfo::operator=(const SetPDriverInfo& rhs)
{
    m_pixelResX = rhs.pixelResX;
    m_pixelResY = rhs.pixelResY;
    m_features = rhs.features;
    m_htoneResX = rhs.htoneResX;
    m_htoneResY = rhs.htoneResY;
    m_printer = rhs.printer;

    if (rhs.printerName != nullptr)
        setName(rhs.printerName);

    return *this;
}

const char* PDriverInfo::setName(const char* name)
{
    free(m_printerName);
    m_printerName = duplicateCtrlString(name);
    return m_printerName;
}

uint32_t PDriverInfo::setNameToNone(MsgCode& msgs)
{
    UNUSED(msgs);
    return setName("none") != nullptr ? 4u : 0u;
}

JobManager::JobManager(CoreWS& ws)
    : m_ws(ws)
    , m_current(nullptr)
    , m_list(nullptr)
{
}

void InterceptManager::init()
{
    m_intercepting = Intercept_None;
    m_shouldIntercept = Intercept_All;
    m_passthrough = Passthrough_None;
    m_wimpReportFlag = false;

    m_ws.spriteparams.setToScreen();
}

namespace riscos {
namespace Sprite {

Selector::Selector()
    : m_areaValue(AreaValue_System)
    , m_area(nullptr)
    , m_id((Header*)nullptr)
{
}

void VDUContext::setToScreen()
{
    setRaw(AreaValue_UserPtr + SpriteReason_SwitchOutputToSprite, 0, 0, 1);
}

} // namespace Sprite
} // namespace riscos

static MyError makePosixError(const char* where)
{
    g_replayError.errnum = errno;
    snprintf(g_replayError.errmess,
             sizeof(g_replayError.errmess),
             "%s failed: %s",
             where,
             strerror(errno));
    return &g_replayError;
}

MyError rma_claim(size_t size, void*& block)
{
    if (size == 0u)
        size = 1u;

    block = malloc(size);
    if (block == nullptr)
        return makePosixError("malloc");

    return nullptr;
}

MyError rma_free(const void* block)
{
    free((void*)block);
    return nullptr;
}

MyError OSGBPB::xwrite(FileHandle file,
                       const void* data,
                       uint32_t size,
                       uint32_t& unwritten)
{
    // Capture backend currently writes line traces to the active output
    // handle. Asset dumping will likely use additional files here too.
    if (size == 0 || data == nullptr) {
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

    unwritten = size - (uint32_t)wrote;
    return nullptr;
}

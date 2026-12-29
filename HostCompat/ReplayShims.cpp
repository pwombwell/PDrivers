#include "kernel.h"
#include "swis.h"

#include "Core/PDriver.h"
#include "Core/PDriverEntry.h"

#include "Core/Constants.h"
#include "Core/FontNameMap.h"
#include "Core/InterceptColTrans.h"
#include "Core/InterceptManager.h"
#include "Core/Job.h"
#include "Core/JobManager.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/PDriverInfo.h"
#include "Core/SpriteMonitor.h"
#include "Core/Workspace.h"
#include "GlobalWS.h"

#include "RLib/Constants/Draw.h"
#include "RLib/Constants/Sprite.h"
#include "RLib/Constants/Service.h"
#include "RLib/Font/ReadDefn.h"
#include "RLib/OS/Convert.h"
#include "RLib/OS/Env.h"
#include "RLib/OS/File.h"
#include "RLib/Font.h"
#include "RLibX/MakePSFont.h"
#include "RLibX/Utils/CtrlStringView.h"

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <string>
#include <vector>

static _kernel_oserror g_replayError;

struct ReplayCallback
{
    OS::callbackFn m_callback;
    void*          m_privateWord;
};

static std::vector<ReplayCallback> g_replayCallbacks;

struct ReplayGlyphAdvance
{
    FontHandle   m_font;
    uint32_t     m_flags;
    std::string  m_text;
    Font::Offset m_advance;
};

static std::vector<ReplayGlyphAdvance> g_replayGlyphAdvances;

extern "C" void HostReplay_AddGlyphAdvance(FontHandle font, uint32_t flags,
                                           const char* text, size_t length,
                                           int32_t dx, int32_t dy)
{
    ReplayGlyphAdvance advance = { font, flags, std::string(text, length), Font::Offset(dx, dy) };
    g_replayGlyphAdvances.push_back(advance);
}

struct ReplayFontDefinition
{
    FontHandle  m_handle;
    std::string m_name;
    int32_t     m_sizeX;
    int32_t     m_sizeY;
    int32_t     m_endX;
    int32_t     m_endY;
    int32_t     m_paintX;
    int32_t     m_paintY;
    bool        m_hasEnd;
    bool        m_hasPaint;
};

struct ReplayFontNameMap
{
    std::string m_riscosName;
    std::string m_alienName;
    uint32_t    m_word;
};

struct ReplayMakePSFontBody
{
    std::string m_name;
    uint32_t    m_flags;
    std::string m_body;
};

static std::vector<ReplayFontDefinition> g_replayFontDefinitions;
static std::vector<ReplayFontNameMap> g_replayFontNameMaps;
static std::vector<ReplayMakePSFontBody> g_makePSFontBodies;

static const ReplayFontDefinition* findReplayFontDefinition(FontHandle handle)
{
    for (size_t i = 0; i < g_replayFontDefinitions.size(); i++) {
        if (g_replayFontDefinitions[i].m_handle == handle)
            return &g_replayFontDefinitions[i];
    }

    return nullptr;
}

extern "C" void HostReplay_SetFontDefn(FontHandle handle,
                                        const char* name,
                                        int32_t sizeX,
                                        int32_t sizeY,
                                        int32_t endX,
                                        int32_t endY)
{
    for (size_t i = 0; i < g_replayFontDefinitions.size(); i++) {
        if (g_replayFontDefinitions[i].m_handle == handle) {
            g_replayFontDefinitions[i].m_name = name != nullptr ? name : "";
            g_replayFontDefinitions[i].m_sizeX = sizeX;
            g_replayFontDefinitions[i].m_sizeY = sizeY;
            g_replayFontDefinitions[i].m_endX = endX;
            g_replayFontDefinitions[i].m_endY = endY;
            g_replayFontDefinitions[i].m_hasEnd = true;
            g_replayFontDefinitions[i].m_hasPaint = false;
            return;
        }
    }

    ReplayFontDefinition definition;
    definition.m_handle = handle;
    definition.m_name = name != nullptr ? name : "";
    definition.m_sizeX = sizeX;
    definition.m_sizeY = sizeY;
    definition.m_endX = endX;
    definition.m_endY = endY;
    definition.m_paintX = 0;
    definition.m_paintY = 0;
    definition.m_hasEnd = true;
    definition.m_hasPaint = false;
    g_replayFontDefinitions.push_back(definition);
}

extern "C" void HostReplay_SetFontPaintPosition(FontHandle handle,
                                                int32_t x,
                                                int32_t y)
{
    for (size_t i = 0; i < g_replayFontDefinitions.size(); i++) {
        if (g_replayFontDefinitions[i].m_handle == handle) {
            g_replayFontDefinitions[i].m_paintX = x;
            g_replayFontDefinitions[i].m_paintY = y;
            g_replayFontDefinitions[i].m_hasPaint = true;
            return;
        }
    }
}

extern "C" void HostReplay_AddFontNameMap(const char* riscosName,
                                       const char* alienName,
                                       uint32_t word)
{
    ReplayFontNameMap map;
    map.m_riscosName = riscosName != nullptr ? riscosName : "";
    map.m_alienName = alienName != nullptr ? alienName : "";
    map.m_word = word;
    g_replayFontNameMaps.push_back(map);
}

extern "C" void HostReplay_AddMakePSFont(const char* fontName,
                                          uint32_t flags,
                                          const char* body,
                                          uint32_t length)
{
    if (fontName == nullptr || body == nullptr)
        return;

    ReplayMakePSFontBody entry;
    entry.m_name = fontName;
    entry.m_flags = flags;
    entry.m_body.assign(body, body + length);
    g_makePSFontBodies.push_back(entry);
}

static const ReplayMakePSFontBody* findMakePSFontBody(const char* fontName,
                                                       uint32_t flags)
{
    if (fontName == nullptr)
        return nullptr;

    for (std::vector<ReplayMakePSFontBody>::const_iterator it = g_makePSFontBodies.begin();
         it != g_makePSFontBodies.end();
         ++it) {
        if (it->m_flags == flags && it->m_name == fontName)
            return &*it;
    }

    return nullptr;
}

extern const uint32_t Module_Version = 465u;
extern const uint32_t PDriverMiscOp_DriverSpecific = 0x80000000u;
extern const uint32_t PDumperMiscOp_DumperSpecific =
    PDriverMiscOp_DriverSpecific + 0x100u;

extern const uint32_t PDumperReason_SetDriver = 0u;
extern const uint32_t PDumperReason_OutputDump = 1u;
extern const uint32_t PDumperReason_ColourSet = 2u;
extern const uint32_t PDumperReason_StartPage = 3u;
extern const uint32_t PDumperReason_EndPage = 4u;
extern const uint32_t PDumperReason_StartJob = 5u;
extern const uint32_t PDumperReason_AbortJob = 6u;
extern const uint32_t PDumperReason_MiscOp = 7u;

extern const uint32_t SpriteType_New16bpp = 5u;
extern const uint32_t SpriteType_New32bpp = 6u;

static bool replayModeVars(OS::Mode mode,
                           uint32_t& modeFlags,
                           uint32_t& nColour,
                           uint32_t& log2bpp)
{
    modeFlags = 0;
    nColour = 255;
    log2bpp = 3;

    uint32_t modeWordValue = mode.toNumber();
    if (modeWordValue < 256u) {
        switch (modeWordValue) {
            case 0: case 18:
                nColour = 1;
                log2bpp = 0;
                return true;

            case 1: case 4: case 8: case 11: case 15: case 19:
                nColour = 3;
                log2bpp = 1;
                return true;

            case 2: case 5: case 9: case 12: case 16: case 20:
            case 22: case 25: case 27:
                nColour = 15;
                log2bpp = 2;
                if (modeWordValue == 27)
                    modeFlags = ModeFlag_GreyscalePalette;
                return true;

            default:
                nColour = 255;
                log2bpp = 3;
                return true;
        }
    }

    Sprite::ModeWord modeWord(mode);
    modeFlags = modeWord.modeFlags();
    switch (modeWord.type()) {
        case Sprite::Type_Bpp1:
            nColour = 1;
            log2bpp = 0;
            return true;

        case Sprite::Type_Bpp2:
            nColour = 3;
            log2bpp = 1;
            return true;

        case Sprite::Type_Bpp4:
            nColour = 15;
            log2bpp = 2;
            return true;

        case Sprite::Type_Bpp8:
            nColour = 255;
            log2bpp = 3;
            return true;

        case Sprite::Type_Bpp16:
            nColour = 32767;
            log2bpp = 4;
            return true;

        case Sprite::Type_Bpp16_565:
            nColour = 65535;
            log2bpp = 4;
            modeFlags |= ModeFlag_64k;
            return true;

        case Sprite::Type_CMYK:
        case Sprite::Type_Bpp32:
            nColour = 0xffffffffu;
            log2bpp = 5;
            return true;

        case Sprite::Type_Packed24:
            nColour = 16777215;
            log2bpp = 6;
            return true;

        default:
            return false;
    }
}
extern const uint32_t UpCall_PDumperAction = 23u;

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

namespace OS {

Unit64 Unit64::sqrt() const
{
    uint64_t v = value;
    uint64_t res = 0;
    uint64_t bit = 1ull << 62;
    while (bit > v)
        bit >>= 2;

    while (bit != 0) {
        if (v >= res + bit) {
            v -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }

    return (uint32_t)res;
}

} // namespace OS

MyError MyError::OOM()
{
    static const MessageTrans::ErrorBlock<sizeof("OutOfMem")> error = {0, "OutOfMem"};

    return error.header;
}

} // namespace riscos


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

extern "C" void config_callback(void)
{
    // This symbol is normally provided by cmhg on RISC OS.  The host replay
    // build only needs its address as the OS_AddCallBack entry point.
}

extern "C" void HostReplay_RunCallbacks(void)
{
    while (!g_replayCallbacks.empty()) {
        ReplayCallback callback = g_replayCallbacks.front();
        g_replayCallbacks.erase(g_replayCallbacks.begin());

        if ((void*)callback.m_callback == (void*)config_callback) {
            (void)config_callback();
            continue;
        }

        debugLog("Host replay: ignoring unsupported callback entry %p private word %p",
                 (void*)callback.m_callback,
                 callback.m_privateWord);
    }
}

PDriverInfo::PDriverInfo(const PDriverInfo& rhs)
    : m_pixelResX(rhs.m_pixelResX)
    , m_pixelResY(rhs.m_pixelResY)
    , m_features(rhs.m_features)
    , m_printerName(rhs.m_printerName)
    , m_htoneResX(rhs.m_htoneResX)
    , m_htoneResY(rhs.m_htoneResY)
    , m_printer(rhs.m_printer)
{
}

PDriverInfo::~PDriverInfo()
{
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
    Utils::String newName;
    if (!Utils::CtrlStringView(name).toString(newName)) {
        m_printerName.clear();
        return nullptr;
    }

    m_printerName = newName;
    return m_printerName.text();
}

uint32_t PDriverInfo::setNameToNone(MsgCode& msgs)
{
    UNUSED(msgs);
    return setName("none") != nullptr ? 4u : 0u;
}

JobManager::JobManager(CoreWS& ws)
    : m_ws(ws)
    , m_current(nullptr)
{
}

#if defined(REPLAY_BACKEND_CAPTURE)
PDriverWS& PDriverWS::instance()
{
    return *(PDriverWS*)Module::instance();
}
#endif

extern "C" void __cpp_initialise(void)
{
}

extern "C" void __cpp_finalise(void)
{
}

extern "C" void pdriver_entry(void)
{
}

static void replayDrawPoint(std::vector<Draw::PathComponent>& path,
                            Draw::DrawOp op, const Draw::Point& point)
{
    path.push_back(op);
    path.push_back(point.x);
    path.push_back(point.y);
}

static Draw::Point replayDrawMidpoint(const Draw::Point& a, const Draw::Point& b)
{
    return Draw::Point(Draw::Unit::fromRaw((int64_t(a.x.raw()) + b.x.raw()) / 2),
                       Draw::Unit::fromRaw((int64_t(a.y.raw()) + b.y.raw()) / 2));
}

static bool replayDrawFlatAxis(int64_t a, int64_t b, int64_t c, int64_t d, int64_t flatness)
{
    return llabs(3 * b - 2 * a - d) <= 3 * flatness &&
           llabs(3 * c - a - 2 * d) <= 3 * flatness;
}

static void replayDrawFlattenCurve(std::vector<Draw::PathComponent>& path, int32_t flatness,
                                   const Draw::Point& a, const Draw::Point& b,
                                   const Draw::Point& c, const Draw::Point& d)
{
    if (replayDrawFlatAxis(a.x.raw(), b.x.raw(), c.x.raw(), d.x.raw(), flatness) &&
        replayDrawFlatAxis(a.y.raw(), b.y.raw(), c.y.raw(), d.y.raw(), flatness)) {
        replayDrawPoint(path, Draw::DrawOp_Line, d);
        return;
    }

    Draw::Point ab = replayDrawMidpoint(a, b);
    Draw::Point bc = replayDrawMidpoint(b, c);
    Draw::Point cd = replayDrawMidpoint(c, d);
    Draw::Point abc = replayDrawMidpoint(ab, bc);
    Draw::Point bcd = replayDrawMidpoint(bc, cd);
    Draw::Point mid = replayDrawMidpoint(abc, bcd);
    replayDrawFlattenCurve(path, flatness, a, ab, abc, mid);
    replayDrawFlattenCurve(path, flatness, mid, bcd, cd, d);
}

// The replay shim handles the raw paths used by glyph winding conversion.
static bool replayDrawFlatten(Draw::Path input, int32_t flatness,
                              std::vector<Draw::PathComponent>& output)
{
    Draw::Point current;
    for (;;) {
        Draw::DrawOp op = input.readOp();
        switch (op) {
        case Draw::DrawOp_Move:
        case Draw::DrawOp_Line:
            current = input.readPoint();
            replayDrawPoint(output, op, current);
            break;
        case Draw::DrawOp_Bezier: {
            Draw::Point control1 = input.readPoint();
            Draw::Point control2 = input.readPoint();
            Draw::Point end = input.readPoint();
            replayDrawFlattenCurve(output, flatness, current, control1, control2, end);
            current = end;
            break;
        }
        case Draw::DrawOp_CloseWithLine:
            output.push_back(op);
            break;
        case Draw::DrawOp_End:
            output.push_back(op);
            return true;
        default:
            return false;
        }
    }
}

extern "C" _kernel_oserror* _swix(int swiNo, unsigned int flags, ...)
{
    va_list args;
    va_start(args, flags);

    if (swiNo == Draw_ProcessPath && (flags & _INR(0,7)) == _INR(0,7)) {
        Draw::Path path(va_arg(args, Draw::PathComponent*));
        uint32_t style = va_arg(args, uint32_t);
        if (style == ProcessPath_Flatten) {
            (void)va_arg(args, const Draw::Matrix*);
            int32_t flatness = va_arg(args, int32_t);
            (void)va_arg(args, int32_t);
            (void)va_arg(args, const Draw::CapJoin*);
            (void)va_arg(args, const Draw::DashPattern*);

            std::vector<Draw::PathComponent> flat;
            bool ok = replayDrawFlatten(path, flatness, flat);
            if (flags & _OUT(0)) {
                uint32_t reason = va_arg(args, uint32_t);
                uint32_t* size = va_arg(args, uint32_t*);
                ok = ok && reason == DrawSpec_Count;
                if (ok)
                    *size = flat.size() * sizeof(Draw::PathComponent) + Draw::Path::OutputHeaderBytes;
            } else {
                Draw::PathComponent* output = va_arg(args, Draw::PathComponent*);
                size_t bytes = flat.size() * sizeof(Draw::PathComponent);
                ok = ok && bytes <= uint32_t(output[1].unit().raw());
                if (ok)
                    memcpy(output, flat.data(), bytes);
            }
            va_end(args);
            if (ok)
                return nullptr;
            g_replayError.errnum = 1;
            strcpy(g_replayError.errmess, "Unable to flatten Draw path");
            return &g_replayError;
        }
    }

    if (swiNo == OS_SpriteOp) {
        uint32_t reason = va_arg(args, uint32_t);
        const Sprite::Area* area = va_arg(args, const Sprite::Area*);
        Sprite::Header* header = va_arg(args, Sprite::Header*);
        uint32_t baseReason = reason & 0xffu;

        if (baseReason == SpriteReason_SelectSprite) {
            Sprite::Header** outHeader = va_arg(args, Sprite::Header**);
            if (outHeader != nullptr)
                *outHeader = header;
            va_end(args);
            return nullptr;
        }

        if (baseReason == SpriteReason_ReadSpriteSize) {
            int* outWidth = va_arg(args, int*);
            int* outHeight = va_arg(args, int*);
            bool* outMask = va_arg(args, bool*);
            OS::Mode* outMode = va_arg(args, OS::Mode*);
            if (header != nullptr) {
                Sprite::HeaderView view(header);
                uint32_t modeFlags, nColour, log2bpp;
                replayModeVars(header->mode, modeFlags, nColour, log2bpp);
                UNUSED(modeFlags);
                UNUSED(nColour);
                uint32_t bpp = log2bpp == 6u ? 24u : (1u << log2bpp);
                if (outWidth != nullptr)
                    *outWidth = (int)view.width((uint8_t)bpp);
                if (outHeight != nullptr)
                    *outHeight = (int)view.height();
                if (outMask != nullptr)
                    *outMask = view.hasMask();
                if (outMode != nullptr)
                    *outMode = header->mode;
            }
            va_end(args);
            return nullptr;
        }

        if (baseReason == SpriteReason_CreateRemovePalette) {
            UNUSED(area);
            (void)va_arg(args, int);
            int* outSize = va_arg(args, int*);
            OS::PaletteBase** outPalette = va_arg(args, OS::PaletteBase**);
            OS::Mode* outMode = va_arg(args, OS::Mode*);
            if (header != nullptr) {
                uint32_t paletteEnd = header->imageOffset < header->maskOffset
                                    ? header->imageOffset
                                    : header->maskOffset;
                int paletteSize = paletteEnd > sizeof(Sprite::Header)
                                ? (int)(paletteEnd - sizeof(Sprite::Header))
                                : 0;
                if (outSize != nullptr)
                    *outSize = paletteSize;
                if (outPalette != nullptr)
                    *outPalette = paletteSize != 0
                                ? (OS::PaletteBase*)((uint8_t*)header + sizeof(Sprite::Header))
                                : nullptr;
                if (outMode != nullptr)
                    *outMode = header->mode;
            }
            va_end(args);
            return nullptr;
        }
    }

    va_end(args);
    return nullptr;
}

MyError PDriver::reset()
{
    return nullptr;
}

SpriteMonitor::~SpriteMonitor()
{
}

MyError SpriteMonitor::start()
{
    setToScreen();
    return nullptr;
}

MyError SpriteMonitor::stop()
{
    return nullptr;
}

MyError InterceptManager::adjust()
{
    return nullptr;
}

MyError InterceptManager::change(Intercept wanted)
{
    UNUSED(wanted);
    return nullptr;
}

MyError EscapeState::enable()
{
    return nullptr;
}

MyError EscapeState::disableAndCheck(MyError err)
{
    return err;
}

MyError EscapeState::checkEscape() {
    return nullptr;
}

MyError CoreJobWS::makePersistentError(MyError srcError)
{
    m_persistentError = true;
    return srcError;
}

MyError CoreJobWS::makePersistentError(const MessageTrans::Error& token)
{
    return makePersistentError(CoreWS::instance().messages.lookupError(token));
}

MyError CoreJobWS::makePersistentNoSuffix(MyError err)
{
    m_persistentError = err != nullptr;
    return err;
}

uint32_t InterceptColTrans::readPalette(uint32_t pixval, uint32_t type)
{
    UNUSED(type);
    if (pixval < 16u) {
        uint32_t grey = pixval * 17u;
        return (grey << 24) | (grey << 16) | (grey << 8);
    }

    return pixval << 8;
}

MyError MsgCode::open()
{
    return nullptr;
}

void MsgCode::close()
{
}

MyError MsgCode::lookupError(const MessageTrans::Error& error,
                             const char* param0,
                             const char* param1,
                             const char* param2,
                             const char* param3)
{
    UNUSED(param0);
    UNUSED(param1);
    UNUSED(param2);
    UNUSED(param3);

    g_replayError.errnum = error.errnum;
    snprintf(g_replayError.errmess,
             sizeof(g_replayError.errmess),
             "%s",
             error.str());
    return &g_replayError;
}

void MsgCode::serviceMessages(OS::Regs& regs)
{
    UNUSED(regs);
}

void InterceptManager::init()
{
    m_intercepting = Intercept_None;
    m_shouldIntercept = Intercept_All;
    m_passthrough = Passthrough_None;
    m_wimpReportFlag = false;

    m_ws.spriteMonitor().setToScreen();
}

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

static const char* replayPSFilePath(const char* filename)
{
    if (filename == nullptr)
        return nullptr;

    if (strcmp(filename, "Printers:ps.PSfiles.Level2.PSprolog2") == 0)
        return "PDriverPS/PSFiles/Level2/PSprolog2";
    if (strcmp(filename, "<PDriver$PSprologue2>") == 0) {
        const char* prologue = getenv("PDriver$PSprologue2");
        return prologue ? prologue : "PDriverPS/PSFiles/Level2/PSprolog2";
    }
    if (strcmp(filename, "<PDriver$PSprologue>") == 0)
        return "PDriverPS/PSFiles/PSprolog";
    if (strcmp(filename, "<PDriver$PSepilogue>") == 0)
        return "PDriverPS/PSFiles/PSepilog";
    if (strcmp(filename, "<PDriver$PSFeed>") == 0 ||
        strcmp(filename, "<PDriver$PSPaper>") == 0) {
        return "/dev/null";
    }

    return filename;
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

MyError XOS_WriteI(uint32_t value)
{
    return XOS_WriteC(value);
}

MyError XOS_WriteC(uint32_t value)
{
    uint8_t c = (uint8_t)value;
    if (write(STDOUT_FILENO, &c, 1) < 0)
        return makePosixError("write");
    return nullptr;
}

MyError XOS_WriteN(const void* buffer, uint32_t len)
{
    if (len == 0 || buffer == nullptr)
        return nullptr;

    if (write(STDOUT_FILENO, buffer, len) < 0)
        return makePosixError("write");
    return nullptr;
}

MyError XOS_SetColour(uint32_t flags, uint32_t colour)
{
    UNUSED(flags);
    UNUSED(colour);
    return nullptr;
}

MyError XOS_CLI(const char* command)
{
    UNUSED(command);
    return nullptr;
}

MyError OS::addCallback(OS::callbackFn callback, void* pw)
{
    if (callback == nullptr)
        return nullptr;

    ReplayCallback replayCallback;
    replayCallback.m_callback = callback;
    replayCallback.m_privateWord = pw;
    g_replayCallbacks.push_back(replayCallback);
    return nullptr;
}

MyError XOS_UpCall(uint32_t r0, uint32_t r1, void* r2)
{
    UNUSED(r0);
    UNUSED(r1);
    UNUSED(r2);
    return nullptr;
}

MyError XOS_ServiceCall(uint32_t code)
{
    UNUSED(code);
    return nullptr;
}

MyError XOS_Byte(uint32_t* r0, uint32_t* r1, uint32_t* r2)
{
    UNUSED(r0);
    UNUSED(r1);
    UNUSED(r2);
    return nullptr;
}

MyError XOS_ModuleRMADesc(uint32_t& largestFree, uint32_t& totalFree)
{
    largestFree = 16u * 1024u * 1024u;
    totalFree = largestFree;
    return nullptr;
}

MyError XOS_ReadMemMapInfo(uint32_t& pageSize)
{
    pageSize = 4096;
    return nullptr;
}

MyError XOS_ReadUnsigned(uint32_t base, const char* text, uint32_t& value)
{
    char* end = nullptr;
    errno = 0;
    unsigned long parsed = strtoul(text != nullptr ? text : "", &end, base);
    if (errno != 0 || end == text)
        value = 0;
    else
        value = (uint32_t)parsed;
    return nullptr;
}

MyError XOS_ReadDynamicArea(int32_t area, void** addressOut)
{
    UNUSED(area);
    if (addressOut != nullptr)
        *addressOut = nullptr;
    return nullptr;
}

MyError XOS_ChangeDynamicArea(int32_t area, int32_t change)
{
    UNUSED(area);
    UNUSED(change);
    return nullptr;
}

MyError XWimp_ClaimFreeMemory(uint32_t reason, uint32_t& bytesInOut, uint32_t& slotOut)
{
    UNUSED(reason);
    slotOut = 1;
    if (bytesInOut == 0)
        bytesInOut = 16u * 1024u * 1024u;
    return nullptr;
}

MyError ColourTrans::invalidateCache()
{
    return nullptr;
}

MyError ColourTrans::returnGCOLForMode(uint32_t paletteEntry,
                                       uint32_t mode,
                                       uint32_t* palette,
                                       uint32_t& gcol)
{
    gcol = 0;
    return nullptr;
}

MyError XOS_Word(uint32_t reason, void* block)
{
    UNUSED(reason);
    UNUSED(block);
    return nullptr;
}

MyError XFont_ReadDefn(FontHandle handle,
                       char* buffer,
                       uint32_t flags,
                       int32_t* xOut,
                       int32_t* yOut)
{
    UNUSED(flags);

    const char* font = "Homerton.Medium";
    int32_t sizeX = 12 * 1000;
    int32_t sizeY = 12 * 1000;

    const ReplayFontDefinition* definition = findReplayFontDefinition(handle);
    if (definition != nullptr) {
        font = definition->m_name.c_str();
        sizeX = definition->m_sizeX;
        sizeY = definition->m_sizeY;
    }

    if (buffer != nullptr)
        strcpy(buffer, font);
    if (xOut != nullptr)
        *xOut = sizeX;
    if (yOut != nullptr)
        *yOut = sizeY;
    return nullptr;
}

MyError XMakePSFont_MakeFont(FileHandle outputHandle,
                             const char* fontName,
                             char* returnNameBuffer,
                             uint32_t* bufferSizeInOut,
                             uint32_t flags)
{
    const char* name = fontName != nullptr ? fontName : "Helvetica";
    size_t needed = strlen(name) + 1;
    if (bufferSizeInOut != nullptr) {
        if (returnNameBuffer != nullptr && *bufferSizeInOut > 0) {
            size_t copy = needed < *bufferSizeInOut ? needed : *bufferSizeInOut;
            memcpy(returnNameBuffer, name, copy);
            returnNameBuffer[*bufferSizeInOut - 1] = '\0';
        }
        *bufferSizeInOut = (uint32_t)needed;
    }

    const ReplayMakePSFontBody* body = findMakePSFontBody(name, flags);
    if (body != nullptr && outputHandle >= 0) {
        uint32_t unwritten = 0;
        return OS::writeBlock(outputHandle,
                              body->m_body.data(),
                              (uint32_t)body->m_body.size(),
                              unwritten);
    }

    return nullptr;
}

MyError MakePSFont::xmakeFont(FileHandle outputHandle,
                              const char* fontName,
                              char* returnNameBuffer,
                              uint32_t* bufferSizeInOut,
                              uint32_t flags)
{
    return XMakePSFont_MakeFont(outputHandle,
                                fontName,
                                returnNameBuffer,
                                bufferSizeInOut,
                                flags);
}

MyError XOS_SpriteInitArea(Sprite::Area* area)
{
    if (area != nullptr)
        area->view().initialiseCheekily(area->size);
    return nullptr;
}

MyError XJPEG_PlotScaled(const void* jpeg,
                         int32_t x,
                         int32_t y,
                         const int32_t* scale,
                         uint32_t length,
                         uint32_t flags)
{
    UNUSED(jpeg);
    UNUSED(x);
    UNUSED(y);
    UNUSED(scale);
    UNUSED(length);
    UNUSED(flags);
    return nullptr;
}

MyError XJPEG_PDriverIntercept(uint32_t on)
{
    UNUSED(on);
    return nullptr;
}

MyError XDraw_Fill(Draw::Path path,
                   uint32_t flags,
                   const Draw::Matrix* matrix,
                   Draw::Unit flatness)
{
    UNUSED(path);
    UNUSED(flags);
    UNUSED(matrix);
    UNUSED(flatness);
    return nullptr;
}

MyError XDraw_Stroke(Draw::Path path,
                     uint32_t flags,
                     const Draw::Matrix* matrix,
                     Draw::Unit flatness,
                     Draw::Unit thickness,
                     const Draw::CapJoin* capJoin,
                     const Draw::DashPattern* dashPattern)
{
    UNUSED(path);
    UNUSED(flags);
    UNUSED(matrix);
    UNUSED(flatness);
    UNUSED(thickness);
    UNUSED(capJoin);
    UNUSED(dashPattern);
    return nullptr;
}

namespace riscos {
namespace OS {

MyError openFile(const char* filename, FileHandle& file)
{
    filename = replayPSFilePath(filename);

    int fd = open(filename, O_RDONLY);
    if (fd < 0)
        return makePosixError("open");

    file = fd;
    return nullptr;
}

MyError closeFile(FileHandle file)
{
    if (file >= 0 && close(file) < 0)
        return makePosixError("close");

    return nullptr;
}

MyError bget(FileHandle file, char& c, bool& eof)
{
    ssize_t got = read(file, &c, 1);
    if (got < 0)
        return makePosixError("read");

    eof = got == 0;
    return nullptr;
}

MyError readBlock(FileHandle file, void* buffer, size_t size, uint32_t& unread)
{
    uint8_t* out = static_cast<uint8_t*>(buffer);
    size_t readTotal = 0;

    while (readTotal < size) {
        ssize_t got = read(file, out + readTotal, size - readTotal);
        if (got < 0) {
            if (errno == EINTR)
                continue;

            unread = uint32_t(size - readTotal);
            return makePosixError("read");
        }
        if (got == 0)
            break;

        readTotal += (size_t)got;
    }

    unread = uint32_t(size - readTotal);
    return nullptr;
}

MyError setExtent(FileHandle file, uint32_t ext)
{
    if (file >= 0 && ftruncate(file, (off_t)ext) < 0)
        return makePosixError("ftruncate");

    return nullptr;
}

MyError getExtent(FileHandle file, uint32_t& ext)
{
    return args(Args_ReadExt, file, 0, ext);
}

MyError args(ArgsReason reason, FileHandle file, uint32_t value, uint32_t& valueOut)
{
    off_t pos = -1;

    switch (reason) {
    case Args_ReadPtr:
        pos = lseek(file, 0, SEEK_CUR);
        break;

    case Args_ReadExt:
    {
        off_t current = lseek(file, 0, SEEK_CUR);
        if (current < 0)
            return makePosixError("lseek");

        pos = lseek(file, 0, SEEK_END);
        if (pos >= 0 && lseek(file, current, SEEK_SET) < 0)
            return makePosixError("lseek");
        break;
    }

    default:
        errno = EINVAL;
        return makePosixError("OS_Args");
    }

    if (pos < 0 || (uint64_t)pos > 0xffffffffu)
        return makePosixError("lseek");

    valueOut = (uint32_t)pos;
    UNUSED(value);
    return nullptr;
}

MyError args(ArgsReason reason, FileHandle file, uint32_t value)
{
    if (reason == Args_SetPtr) {
        if (lseek(file, (off_t)value, SEEK_SET) < 0)
            return makePosixError("lseek");

        return nullptr;
    }

    if (reason == Args_SetExt)
        return setExtent(file, value);

    uint32_t ignored = 0;
    return args(reason, file, value, ignored);
}

bool readEscapeState()
{
    return false;
}

} // namespace OS

namespace Font {

MyError readScaleFactor(uint32_t& x, uint32_t& y)
{
    x = 400;
    y = 400;
    return nullptr;
}

MyError listFonts(char* buffer, int32_t* context, int32_t path)
{
    UNUSED(path);

    if (context == nullptr)
        return nullptr;

    if (*context < 0) {
        *context = 0;
        if (buffer != nullptr)
            strcpy(buffer, "Homerton.Medium");
    } else {
        *context = -1;
        if (buffer != nullptr)
            *buffer = '\0';
    }

    return nullptr;
}

static bool replayCopyString(char* out, uint32_t outSize, const char* text)
{
    if (outSize == 0 || text == nullptr || text[0] == '\0')
        return false;

    size_t length = strlen(text);
    if (length + 1 > outSize)
        return false;

    memcpy(out, text, length + 1);
    return true;
}

static bool replayAppendPathComponent(char* out,
                                      uint32_t outSize,
                                      uint32_t& pos,
                                      const char* component,
                                      uint32_t componentLength)
{
    if (componentLength == 0)
        return true;

    if (pos != 0 && out[pos - 1] != '/') {
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = '/';
    }

    for (uint32_t i = 0; i < componentLength; ++i) {
        char c = component[i];
        if (c == '.')
            c = '/';
        if (pos + 1 >= outSize)
            return false;
        out[pos++] = c;
    }

    out[pos] = '\0';
    return true;
}

static bool replayMakeEncodingFilename(const Font::Identifier& identifier,
                                       char* path,
                                       uint32_t pathSize)
{
    const Utils::StringView encoding = identifier.findField(Font::Identifier::Field_Encoding);
    if (encoding.isNull() || encoding.empty())
        return false;

    const char* root = getenv("PDRIVERPDF_FONT_ROOT");
    if (root == nullptr)
        root = getenv("PDF_FONT_ROOT");
    if (root == nullptr)
        return false;

    uint32_t rootLength = (uint32_t)strlen(root);
    if (rootLength + 1 > pathSize)
        return false;

    memcpy(path, root, rootLength);
    path[rootLength] = '\0';

    uint32_t pos = rootLength;
    return replayAppendPathComponent(path, pathSize, pos, "Encodings", 9) &&
           replayAppendPathComponent(path,
                                     pathSize,
                                     pos,
                                     encoding.data(),
                                     (uint32_t)encoding.length());
}

MyError readEncodingFilename(FontHandle font, char* path, uint32_t pathSize)
{
    if (pathSize == 0)
        return nullptr;

    path[0] = '\0';

    const char* overridePath = getenv("PDRIVERPDF_ENCODING_FILE");
    if (replayCopyString(path, pathSize, overridePath))
        return nullptr;

    const ReplayFontDefinition* definition = findReplayFontDefinition(font);
    if (definition == nullptr)
        return nullptr;

    const Font::Identifier identifier(Utils::StringView(definition->m_name.c_str(),
                                                        definition->m_name.size()));
    (void)replayMakeEncodingFilename(identifier, path, pathSize);
    return nullptr;
}

static bool replayScanOffsetIsUsable(int32_t dx, int32_t dy)
{
    return dx > -10000000 && dx < 10000000 &&
           dy > -10000000 && dy < 10000000;
}

static MyError replayScanString(FontHandle handle,
                                uint32_t flags,
                                Font::Offset& offset,
                                uint32_t length,
                                uint32_t* splitOut)
{
    int32_t sizeX = 12 * 1000;
    const ReplayFontDefinition* definition = findReplayFontDefinition(handle);
    if ((flags & Font::PaintFlag_Matrix) == 0 &&
        definition != nullptr && definition->m_hasEnd && definition->m_hasPaint) {
        int32_t dx = definition->m_endX - definition->m_paintX;
        int32_t dy = definition->m_endY - definition->m_paintY;
        if (replayScanOffsetIsUsable(dx, dy)) {
            offset.dx = OS::Millipoint(dx);
            offset.dy = OS::Millipoint(dy);
            if (splitOut != nullptr)
                *splitOut = length;

            return nullptr;
        }
    }

    {
        if (definition != nullptr && definition->m_sizeX > 0)
            sizeX = definition->m_sizeX;

        offset.dx = OS::Millipoint((int32_t)length * sizeX / 2);
        offset.dy = OS::Millipoint(0);
    }

    if (splitOut != nullptr)
        *splitOut = length;

    return nullptr;
}

// Infers flags based on params (Length & FontHandle)
MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   Font::Offset& offset)
{
    ScanStringFlag flags(ScanStringFlag_Length | ScanStringFlag_UseHandle);
    return replayScanString(handle, flags, offset, uint32_t(len), nullptr);
}

// Infers flags based on params (Length, FontHandle & Kerning)
MyError scanStringWithKerning(FontHandle handle, const uint8_t* str, size_t len,
                              Font::Offset& offset)
{
    ScanStringFlag flags(ScanStringFlag_Length |
                         ScanStringFlag_UseHandle |
                         ScanStringFlag_Kern);
    return replayScanString(handle, flags, offset, uint32_t(len), nullptr);
}

MyError scanGlyphString(FontHandle handle, const uint8_t* str, size_t len,
                        ScanStringFlag flags, Font::Offset& offset)
{
    debugLog("Replay glyph scan font=%u flags=%u bytes=%u", handle, uint32_t(flags), uint32_t(len));
    for (auto it = g_replayGlyphAdvances.rbegin(); it != g_replayGlyphAdvances.rend(); ++it) {
        const ReplayGlyphAdvance& advance = *it;
        if (advance.m_font == handle && advance.m_flags == uint32_t(flags) &&
            advance.m_text.size() == len && memcmp(advance.m_text.data(), str, len) == 0) {
            offset = advance.m_advance;
            break;
        }
    }
    // Old captures have no individual measurements.
    return nullptr;
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset)
{
    UNUSED(str);
    UNUSED(coordBlock);
    return replayScanString(handle, flags, offset, uint32_t(len), nullptr);
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, Font::Offset& offset)
{
    UNUSED(str);
    return replayScanString(handle, flags, offset, uint32_t(len), nullptr);
}

MyError scanString(FontHandle handle, const uint8_t* str, size_t len,
                   ScanStringFlag flags, const ScanStringBlock& coordBlock,
                   Font::Offset& offset, uint32_t& splitCount)
{
    UNUSED(str);
    UNUSED(coordBlock);
    return replayScanString(handle, flags, offset, uint32_t(len), &splitCount);
}

MyError scanString(FontHandle handle,
                   const uint8_t* str,
                   uint32_t flags,
                   Font::Offset& offset,
                   const ScanStringBlock& coordBlock,
                   uint32_t length,
    uint32_t* splitOut)
{
    UNUSED(str);
    UNUSED(coordBlock);
    return replayScanString(handle, flags, offset, length, splitOut);
}

MyError scanString(FontHandle handle,
                   const uint8_t* str,
                   uint32_t flags,
                   Font::Offset& offset,
                   uint32_t length,
    uint32_t* splitOut)
{
    UNUSED(str);
    return replayScanString(handle, flags, offset, length, splitOut);
}

MyError enumerateCharacters(FontHandle font,
                            uint32_t character,
                            int32_t& nextCharacter,
                            int32_t& internalCode)
{
    UNUSED(font);

    if (character > 255) {
        nextCharacter = -1;
        internalCode = -1;
        return nullptr;
    }

    if (character < 32)
        nextCharacter = 32;
    else if (character == 255)
        nextCharacter = -1;
    else
        nextCharacter = (int32_t)character + 1;

    internalCode = character < 32 ? -1 : (int32_t)character;
    return nullptr;
}

ReadDefn::ReadDefn()
    : m_buffer(nullptr)
    , m_pointsX(Font::PointSize::fromInt(12))
    , m_pointsY(Font::PointSize::fromInt(12))
    , m_dpiX(400)
    , m_dpiY(400)
    , m_age(0)
    , m_usageCount(0)
{
}

ReadDefn::~ReadDefn()
{
    delete[] m_buffer;
}

MyError ReadDefn::init(FontHandle handle)
{
    delete[] m_buffer;

    const ReplayFontDefinition* definition = findReplayFontDefinition(handle);
    const char* font = definition != nullptr ? definition->m_name.c_str() : "Homerton.Medium";
    size_t size = strlen(font) + 1;
    m_buffer = new char[size];
    if (m_buffer == nullptr)
        return MyError::OOM();

    memcpy(m_buffer, font, size);
    m_pointsX = Font::PointSize::fromRaw(definition != nullptr ? definition->m_sizeX : 12 * 1000);
    m_pointsY = Font::PointSize::fromRaw(definition != nullptr ? definition->m_sizeY : 12 * 1000);
    return nullptr;
}

} // namespace Font

namespace OS {

uint32_t readVarValSize(char const* var, VarType varType)
{
    UNUSED(var);
    UNUSED(varType);
    return 0;
}

MyError xreadVarVal(char const* var,
                    char* value,
                    int size,
                    int context,
                    VarType varType,
                    int& used,
                    int& contextOut,
                    VarType& varTypeOut)
{
    UNUSED(var);
    UNUSED(value);
    UNUSED(size);
    UNUSED(varType);
    used = 0;
    contextOut = context;
    varTypeOut = VarType_String;
    return nullptr;
}

MyError setVarVal(char const* var, void const* value, size_t size, VarType varType)
{
    UNUSED(var);
    UNUSED(value);
    UNUSED(size);
    UNUSED(varType);
    return nullptr;
}

MyError gsTrans(const char* string, char* buffer, size_t size, uint32_t& written, bool& overflowed)
{
    overflowed = false;
    return gsTrans(string, buffer, size, written);
}

MyError gsTrans(const char* string, char* buffer, size_t size, uint32_t& written)
{
    if (string == nullptr || buffer == nullptr || size == 0) {
        written = 0;
        return nullptr;
    }

    size_t len = strlen(string);
    if (len >= size)
        len = size - 1;

    memcpy(buffer, string, len);
    buffer[len] = '\0';
    written = (uint32_t)len;
    return nullptr;
}

MyError binaryToDecimal(int32_t value, char* buffer, size_t size, uint32_t& written)
{
    int count = snprintf(buffer, size, "%d", value);
    if (count < 0)
        return makePosixError("snprintf");
    written = (uint32_t)count;
    return nullptr;
}

MyError convertCardinal4(uint32_t value, char* buffer, uint32_t size)
{
    if (snprintf(buffer, size, "%u", value) < 0)
        return makePosixError("snprintf");
    return nullptr;
}

MyError xreadModeVariable(Mode mode, ModeVar var, uint32_t& value)
{
    uint32_t modeFlags, nColour, log2bpp;
    replayModeVars(mode, modeFlags, nColour, log2bpp);

    switch (var) {
    case ModeVar_ModeFlags:
        value = modeFlags;
        break;
    case ModeVar_NColour:
        value = nColour;
        break;
    case ModeVar_Log2BPP:
        value = log2bpp;
        break;
    case ModeVar_Log2BPC:
        value = log2bpp;
        break;
    case ModeVar_XEigFactor:
    case ModeVar_YEigFactor:
        value = 1;
        break;
    }
    return nullptr;
}

MyError xreadDynamicArea(DynamicAreaNo area, void*& address, int& size, int& sizeLimit)
{
    UNUSED(area);
    address = nullptr;
    size = 0;
    sizeLimit = 0;
    return nullptr;
}

} // namespace OS
} // namespace riscos

MyError OS::writeBlock(FileHandle file,
                       const void* data,
                       size_t size,
                       uint32_t& unwritten)
{
    // Capture backend writes traces to the active output handle.
    if (size == 0 || data == nullptr) {
        unwritten = 0;
        return nullptr;
    }

    int fd = file;
    if (fd <= 0)
        fd = STDOUT_FILENO;

    ssize_t wrote = write(fd, data, (size_t)size);
    if (wrote < 0) {
        unwritten = uint32_t(size);
        return makePosixError("write");
    }

    unwritten = uint32_t(size - wrote);
    return nullptr;
}

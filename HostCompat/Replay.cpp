#include "Core/PDriver.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/MiscOp.h"
#include "Core/Workspace.h"
#include "Common/PlotDraw.h"
#include "GlobalWS.h"

#include "RLib/Constants/Sprite.h"
#include "RLibX/ColourTrans.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

extern "C" void HostReplay_RunCallbacks(void);

struct ReplayDrawBlock;

struct ReplayPageboxResult
{
    uint32_t m_copiesIn;
    uint32_t m_copiesOut;
    uint32_t m_rectId;
    Rect<OS::Unit> m_box;
    uint32_t m_bg;
    Point<OS::Millipoint> m_bottomLeft;
    Offset<OS::Unit> m_offset;
    Size<OS::Unit> m_size;
    Geometry::LinearTransform m_transform;
};

struct ReplayState
{
    CoreWS& m_ws;
    bool m_configured;
    bool m_jobFinalised;
    uint32_t m_dispatched;
    uint32_t m_skipped;
    ReplayDrawBlock* m_drawBlock;
    std::string m_drawOp;
    std::vector<std::string> m_drawBeginTokens;
    std::vector<ReplayPageboxResult> m_pageboxResults;
    size_t m_nextPageboxSetupResult;
};


// Capture can only start capturing once a job is allocated (as only a job has
// a file handle. Hard-code some Acorn->Postscript font mappings.
struct FontNameMappings {
    const char* riscos;
    const char* alien;
};

static const FontNameMappings s_fontMappings[] = {
    { R"(\FSelwyn\EAdobe.Special)",                        "ZapfDingbats" },
    { R"(\FChurchill.Medium.Italic\EAdobe.Standard)",      "ZapfChancery-MediumItalic" },
    { R"(\FTrinity.Medium\EAdobe.Standard)",               "Times-Roman" },
    { R"(\FTrinity.Medium.Italic\EAdobe.Standard)",        "Times-Italic" },
    { R"(\FTrinity.Bold.Italic\EAdobe.Standard)",          "Times-BoldItalic" },
    { R"(\FTrinity.Bold\EAdobe.Standard)",                 "Times-Bold" },
    { R"(\FSidney\EAdobe.Special)",                        "Symbol" },
    { R"(\FPembroke.Medium\EAdobe.Standard)",              "Palatino-Roman" },
    { R"(\FPembroke.Medium.Italic\EAdobe.Standard)",       "Palatino-Italic" },
    { R"(\FPembroke.Bold.Italic\EAdobe.Standard)",         "Palatino-BoldItalic" },
    { R"(\FPembroke.Bold\EAdobe.Standard)",                "Palatino-Bold" },
    { R"(\FNewHall.Medium\EAdobe.Standard)",               "NewCenturySchlbk-Roman" },
    { R"(\FNewHall.Medium.Italic\EAdobe.Standard)",        "NewCenturySchlbk-Italic" },
    { R"(\FNewHall.Bold.Italic\EAdobe.Standard)",          "NewCenturySchlbk-BoldItalic" },
    { R"(\FNewHall.Bold\EAdobe.Standard)",                 "NewCenturySchlbk-Bold" },
    { R"(\FHomerton.Medium.Oblique\EAdobe.Standard)",      "Helvetica-Oblique" },
    { R"(\FHomerton.Narrow.Oblique\EAdobe.Standard)",      "Helvetica-Narrow-Oblique" },
    { R"(\FHomerton.Narrow.Bold.Oblique\EAdobe.Standard)", "Helvetica-Narrow-BoldOblique" },
    { R"(\FHomerton.Narrow.Bold\EAdobe.Standard)",         "Helvetica-Narrow-Bold" },
    { R"(\FHomerton.Narrow\EAdobe.Standard)",              "Helvetica-Narrow" },
    { R"(\FHomerton.Bold.Oblique\EAdobe.Standard)",        "Helvetica-BoldOblique" },
    { R"(\FHomerton.Bold\EAdobe.Standard)",                "Helvetica-Bold" },
    { R"(\FHomerton.Medium\EAdobe.Standard)",              "Helvetica" },
    { R"(\FCorpus.Medium.Oblique\EAdobe.Standard)",        "Courier-Oblique" },
    { R"(\FCorpus.Bold.Oblique\EAdobe.Standard)",          "Courier-BoldOblique" },
    { R"(\FCorpus.Bold\EAdobe.Standard)",                  "Courier-Bold" },
    { R"(\FCorpus.Medium\EAdobe.Standard)",                "Courier" },
    { R"(\FRobinson.Light.Italic\EAdobe.Standard)",        "Bookman-LightItalic" },
    { R"(\FRobinson.Light\EAdobe.Standard)",               "Bookman-Light" },
    { R"(\FRobinson.Demi.Italic\EAdobe.Standard)",         "Bookman-DemiItalic" },
    { R"(\FRobinson.Demi\EAdobe.Standard)",                "Bookman-Demi" },
    { R"(\FClare.Demi.Oblique\EAdobe.Standard)",           "AvantGarde-DemiOblique" },
    { R"(\FClare.Demi\EAdobe.Standard)",                   "AvantGarde-Demi" },
    { R"(\FClare.Medium.Oblique\EAdobe.Standard)",         "AvantGarde-BookOblique" },
    { R"(\FClare.Medium\EAdobe.Standard)",                 "AvantGarde-Book" }
};

// TODO(capture-replay): this dispatcher currently replays scalar arguments
// only. For faithful backend replay, integrate an asset catalog (sprites,
// JPEGs, etc) and route SWI-like queries via host shims.

static const FileHandle kReplayFile = 1;

extern "C" void HostReplay_AddGlyphAdvance(FontHandle font, uint32_t flags,
                                           const char* text, size_t length,
                                           int32_t dx, int32_t dy);
extern "C" void HostReplay_SetFontDefn(FontHandle handle,
                                        const char* name,
                                        int32_t sizeX,
                                        int32_t sizeY,
                                        int32_t endX,
                                        int32_t endY);
extern "C" void HostReplay_SetFontPaintPosition(FontHandle handle,
                                                int32_t x,
                                                int32_t y);
extern "C" void HostReplay_AddFontNameMap(const char* riscosName,
                                       const char* alienName,
                                       uint32_t word);
extern "C" void HostReplay_AddMakePSFont(const char* fontName,
                                          uint32_t flags,
                                          const char* body,
                                          uint32_t length);

static void decodeQuotedBytes(const std::string& text, std::vector<uint8_t>& out);

static void usage(const char* argv0)
{
    fprintf(stderr, "Usage: %s <capture-trace>\n", argv0);
}

static std::string numericToken(const std::string& token)
{
    size_t begin = 0;
    size_t end = token.size();

    while (begin < end &&
           (token[begin] == '{' || token[begin] == '}' ||
            token[begin] == '[' || token[begin] == ']' ||
            token[begin] == '(' || token[begin] == ')' ||
            token[begin] == '\'' || token[begin] == '"'))
        begin++;

    while (end > begin &&
           (token[end - 1] == '{' || token[end - 1] == '}' ||
            token[end - 1] == '[' || token[end - 1] == ']' ||
            token[end - 1] == '(' || token[end - 1] == ')' ||
            token[end - 1] == '\'' || token[end - 1] == '"'))
        end--;

    return token.substr(begin, end - begin);
}

static bool parseSigned(const std::string& token, int32_t& out)
{
    const std::string numeric = numericToken(token);
    char* end = nullptr;
    long long value = strtoll(numeric.c_str(), &end, 0);
    if (end == nullptr || *end != '\0')
        return false;

    out = (int32_t)value;
    return true;
}

static bool parseUnsigned(const std::string& token, uint32_t& out)
{
    const std::string numeric = numericToken(token);
    char* end = nullptr;
    unsigned long long value = strtoull(numeric.c_str(), &end, 0);
    if (end == nullptr || *end != '\0') {
        end = nullptr;
        value = strtoull(numeric.c_str(), &end, 16);
        if (end == nullptr || *end != '\0')
            return false;
    }

    out = (uint32_t)value;
    return true;
}

static int32_t argSigned(const std::vector<std::string>& tokens, size_t index, int32_t fallback)
{
    if (index >= tokens.size())
        return fallback;

    int32_t parsed = fallback;
    if (!parseSigned(tokens[index], parsed))
        return fallback;

    return parsed;
}

static uint32_t argUnsigned(const std::vector<std::string>& tokens, size_t index, uint32_t fallback)
{
    if (index >= tokens.size())
        return fallback;

    uint32_t parsed = fallback;
    if (!parseUnsigned(tokens[index], parsed))
        return fallback;

    return parsed;
}

static bool applyError(const char* op, uint32_t lineNumber, MyError err)
{
    if (err == nullptr)
        return false;

    fprintf(stderr,
            "Replay error at line %u in %s: %d %s\n",
            lineNumber,
            op,
            err.errnum(),
            err.message());
    return true;
}

static MyError allocateReplayJob(ReplayState& replay, bool illustration)
{
    CoreJobWS* job = managejob_allocate(kReplayFile, illustration, replay.m_ws);
    if (job == nullptr)
        return MyError::OOM();

    replay.m_ws.jobMgr().currentRef() = job;
    replay.m_jobFinalised = false;
    return nullptr;
}

static CoreJobWS& currentJob(ReplayState& replay)
{
    return *replay.m_ws.currentJob();
}

static Draw::Unit drawUnitArg(const std::vector<std::string>& tokens,
                              size_t index,
                              int32_t fallback)
{
    return Draw::Unit::fromRaw(argSigned(tokens, index, fallback));
}

struct ReplayDash
{
    std::vector<uint32_t> m_storage;

    const Draw::DashPattern* pattern() const {
        if (m_storage.empty())
            return nullptr;

        return (const Draw::DashPattern*)(const void*)&m_storage[0];
    }

    bool set(Draw::Unit startOffset, uint32_t elementCount) {
        m_storage.assign(elementCount + 2, 0);
        m_storage[0] = (uint32_t)startOffset.raw();
        m_storage[1] = elementCount;
        return true;
    }

    bool setElement(uint32_t index, Draw::Unit value) {
        if (m_storage.empty() || index + 2 >= m_storage.size())
            return false;

        m_storage[index + 2] = (uint32_t)value.raw();
        return true;
    }
};

struct ReplayDrawBlock
{
    std::vector<Draw::PathComponent> m_path;
    Draw::Matrix                     m_matrix;
    Draw::CapJoin                    m_capJoin;
    ReplayDash                       m_dash;
    bool                             m_hasMatrix;
    bool                             m_hasCapJoin;
    uint32_t                         m_dashIndex;

    ReplayDrawBlock()
        : m_matrix(Draw::Matrix::identity())
        , m_hasMatrix(false)
        , m_hasCapJoin(false)
        , m_dashIndex(0)
    {
        m_capJoin.m_capJoinWord = 0;
        m_capJoin.m_miterLimit = Draw::Unit::zero();
    }

    Draw::Path path() {
        if (m_path.empty())
            m_path.push_back(Draw::DrawOp_End);

        return Draw::Path(&m_path[0]);
    }

    const Draw::Matrix* matrix() const {
        return m_hasMatrix ? &m_matrix : nullptr;
    }

    const Draw::CapJoin* capJoin() const {
        return &m_capJoin;
    }

    const Draw::DashPattern* dash() const {
        return m_dash.pattern();
    }
};

static bool pushDrawPoint(std::vector<Draw::PathComponent>& path,
                          Draw::DrawOp op,
                          const std::vector<std::string>& tokens)
{
    if (tokens.size() < 3)
        return false;

    path.push_back(op);
    path.push_back(Draw::Unit::fromRaw(argSigned(tokens, 1, 0)));
    path.push_back(Draw::Unit::fromRaw(argSigned(tokens, 2, 0)));
    return true;
}

static bool isDrawBeginOp(const std::string& op)
{
    return op == "draw_boundaryonly_begin" ||
           op == "draw_interiornobdry_begin" ||
           op == "draw_interior_begin" ||
           op == "draw_interiorwithbdry_begin" ||
           op == "draw_strokenobdry_begin" ||
           op == "draw_stroke_begin" ||
           op == "draw_strokewithbdry_begin" ||
           op == "draw_thinstroke_begin";
}

static MyError dispatchDrawBlock(ReplayDrawBlock& block,
                                 const std::string& op,
                                 const std::vector<std::string>& beginTokens,
                                 CoreJobWS& job)
{
    if (op == "draw_boundaryonly_begin")
        return draw_boundaryonly(block.path(),
                                 block.matrix(),
                                 drawUnitArg(beginTokens, 1, 0),
                                 job);

    if (op == "draw_interiornobdry_begin" ||
        op == "draw_interior_begin" ||
        op == "draw_interiorwithbdry_begin") {
        uint32_t flags = argUnsigned(beginTokens, 1, 0);
        Draw::Unit flatness = drawUnitArg(beginTokens, 2, 0);
        if (op == "draw_interiornobdry_begin")
            return draw_interiornobdry(block.path(), flags, block.matrix(), flatness, job);
        if (op == "draw_interior_begin")
            return draw_interior(block.path(), flags, block.matrix(), flatness, job);
        return draw_interiorwithbdry(block.path(), flags, block.matrix(), flatness, job);
    }

    if (op == "draw_strokenobdry_begin" ||
        op == "draw_stroke_begin" ||
        op == "draw_strokewithbdry_begin") {
        Draw::Unit flatness = drawUnitArg(beginTokens, 1, 0);
        Draw::Unit thickness = drawUnitArg(beginTokens, 2, 0);
        if (op == "draw_strokenobdry_begin")
            return draw_strokenobdry(block.path(), block.matrix(), flatness, thickness,
                                     block.capJoin(), block.dash(), job);
        if (op == "draw_stroke_begin")
            return draw_stroke(block.path(), block.matrix(), flatness, thickness,
                               block.capJoin(), block.dash(), job);
        return draw_strokewithbdry(block.path(), block.matrix(), flatness, thickness,
                                   block.capJoin(), block.dash(), job);
    }

    return draw_thinstroke(block.path(),
                           block.matrix(),
                           drawUnitArg(beginTokens, 1, 0),
                           block.dash(),
                           job);
}

static Draw::Matrix argMatrix(const std::vector<std::string>& tokens,
                              size_t offset)
{
    Draw::Matrix matrix;

    matrix.a = Draw::TransformUnit::fromRaw(argSigned(tokens, offset, 65536));
    matrix.b = Draw::TransformUnit::fromRaw(argSigned(tokens, offset, 0));
    matrix.c = Draw::TransformUnit::fromRaw(argSigned(tokens, offset, 0));
    matrix.d = Draw::TransformUnit::fromRaw(argSigned(tokens, offset, 65536));
    matrix.e = Draw::Unit::fromRaw(argSigned(tokens, offset, 0));
    matrix.f = Draw::Unit::fromRaw(argSigned(tokens, offset, 0));

    return matrix;
}

static Font::PaintTransform argFontMatrix(const std::vector<std::string>& tokens,
                                  size_t offset)
{
    Font::PaintTransform matrix;

    matrix.a = Draw::TransformUnit::fromRaw(argSigned(tokens, offset, 65536));
    matrix.b = Draw::TransformUnit::fromRaw(argSigned(tokens, offset + 1, 0));
    matrix.c = Draw::TransformUnit::fromRaw(argSigned(tokens, offset + 2, 0));
    matrix.d = Draw::TransformUnit::fromRaw(argSigned(tokens, offset + 3, 65536));
    matrix.e = OS::Millipoint(argSigned(tokens, offset + 4, 0));
    matrix.f = OS::Millipoint(argSigned(tokens, offset + 5, 0));

    return matrix;
}

static bool collectDrawBlockLine(const std::vector<std::string>& tokens,
                                 uint32_t lineNumber,
                                 ReplayState& replay,
                                 MyError& err)
{
    ReplayDrawBlock& block = *replay.m_drawBlock;
    const std::string& op = tokens[0];

    if (op == "draw_matrix") {
        if (tokens.size() > 1 && tokens[1] == "null") {
            block.m_hasMatrix = false;
            return true;
        }

        block.m_matrix = argMatrix(tokens, 1);
        block.m_hasMatrix = true;
        return true;
    }

    if (op == "draw_capjoin") {
        if (tokens.size() > 1 && tokens[1] == "null") {
            block.m_hasCapJoin = false;
            return true;
        }

        block.m_capJoin.m_capJoinWord = argUnsigned(tokens, 1, 0);
        block.m_capJoin.m_miterLimit = drawUnitArg(tokens, 2, 0);
        block.m_hasCapJoin = true;
        return true;
    }

    if (op == "draw_dash") {
        if (tokens.size() > 1 && tokens[1] == "null") {
            block.m_dash.m_storage.clear();
            return true;
        }

        block.m_dash.set(drawUnitArg(tokens, 1, 0), argUnsigned(tokens, 2, 0));
        block.m_dashIndex = 0;
        return true;
    }

    if (op == "draw_dash_element") {
        if (!block.m_dash.setElement(block.m_dashIndex, drawUnitArg(tokens, 1, 0)))
            fprintf(stderr, "Ignoring stray dash element at line %u\n", lineNumber);
        else
            block.m_dashIndex++;
        return true;
    }

    if (op == "draw_path_begin")
        return true;
    if (op == "draw_path_end") {
        block.m_path.push_back(Draw::DrawOp_End);
        return true;
    }
    if (op == "draw_path_move")
        return pushDrawPoint(block.m_path, Draw::DrawOp_Move, tokens);
    if (op == "draw_path_move_internal")
        return pushDrawPoint(block.m_path, Draw::DrawOp_MoveInternal, tokens);
    if (op == "draw_path_gap")
        return pushDrawPoint(block.m_path, Draw::DrawOp_Gap, tokens);
    if (op == "draw_path_line")
        return pushDrawPoint(block.m_path, Draw::DrawOp_Line, tokens);
    if (op == "draw_path_close_gap") {
        block.m_path.push_back(Draw::DrawOp_CloseWithGap);
        return true;
    }
    if (op == "draw_path_close_line") {
        block.m_path.push_back(Draw::DrawOp_CloseWithLine);
        return true;
    }
    if (op == "draw_path_bezier") {
        block.m_path.push_back(Draw::DrawOp_Bezier);
        for (size_t i = 1; i <= 6; i++)
            block.m_path.push_back(Draw::Unit::fromRaw(argSigned(tokens, i, 0)));
        return true;
    }

    if (op == "draw_end") {
        err = dispatchDrawBlock(block, replay.m_drawOp, replay.m_drawBeginTokens, currentJob(replay));
        delete replay.m_drawBlock;
        replay.m_drawBlock = nullptr;
        replay.m_drawOp.clear();
        replay.m_drawBeginTokens.clear();
        return true;
    }

    fprintf(stderr, "Skipping unknown draw block op at line %u: %s\n", lineNumber, op.c_str());
    return true;
}

static MyError ensureConfigured(ReplayState& replay)
{
    if (replay.m_configured)
        return nullptr;

    MyError err = configure_init(replay.m_ws);
    if (err == nullptr)
        replay.m_configured = true;

    return err;
}


static MyError ensureJob(ReplayState& replay)
{
    MyError err = ensureConfigured(replay);
    if (err != nullptr)
        return err;

    if (replay.m_ws.currentJob() != nullptr)
        return nullptr;

    err = allocateReplayJob(replay, false);
    if (err != nullptr)
        return err;

    return managejob_init(nullptr, *replay.m_ws.currentJob());
}

static MyError applyCapturedPageboxNextboxResult(const std::vector<std::string>& tokens,
                                                 ReplayState& replay)
{
    MyError err = ensureJob(replay);
    if (err != nullptr)
        return err;

    if (tokens.size() < 3)
        return nullptr;

    const uint32_t copiesOut = argUnsigned(tokens, 2, 0);
    uint32_t copies = argUnsigned(tokens, 1, 1);
    uint32_t rectId = 0;
    Rect<OS::Unit> box;
    err = pagebox_nextbox(copies, rectId, box, currentJob(replay));

    if (err != nullptr || copiesOut == 0 || tokens.size() < 19)
        return err;

    CoreJobWS& job = currentJob(replay);

    job.usersbg = argUnsigned(tokens, 8, job.usersbg);
    job.usersbottomleft.x = OS::Millipoint(argSigned(tokens, 9, job.usersbottomleft.x.raw()));
    job.usersbottomleft.y = OS::Millipoint(argSigned(tokens, 10, job.usersbottomleft.y.raw()));
    job.usersoffset.dx = OS::Unit(argSigned(tokens, 11, job.usersoffset.dx.raw()));
    job.usersoffset.dy = OS::Unit(argSigned(tokens, 12, job.usersoffset.dy.raw()));
    job.usersbox.width = OS::Unit(argSigned(tokens, 13, job.usersbox.width.raw()));
    job.usersbox.height = OS::Unit(argSigned(tokens, 14, job.usersbox.height.raw()));
    job.userstransform.a = Draw::TransformUnit::fromRaw(argSigned(tokens, 15, job.userstransform.a.raw()));
    job.userstransform.b = Draw::TransformUnit::fromRaw(argSigned(tokens, 16, job.userstransform.b.raw()));
    job.userstransform.c = Draw::TransformUnit::fromRaw(argSigned(tokens, 17, job.userstransform.c.raw()));
    job.userstransform.d = Draw::TransformUnit::fromRaw(argSigned(tokens, 18, job.userstransform.d.raw()));

    return nullptr;
}

static bool parseCapturedPageboxNextboxResult(const std::vector<std::string>& tokens,
                                              ReplayPageboxResult& result)
{
    if (tokens.size() < 19 || tokens[0] != "pagebox_nextbox_result")
        return false;

    result.m_copiesIn = argUnsigned(tokens, 1, 1);
    result.m_copiesOut = argUnsigned(tokens, 2, 0);
    if (result.m_copiesOut == 0)
        return false;

    result.m_rectId = argUnsigned(tokens, 3, 0);
    result.m_box.x0 = OS::Unit(argSigned(tokens, 4, 0));
    result.m_box.y0 = OS::Unit(argSigned(tokens, 5, 0));
    result.m_box.x1 = OS::Unit(argSigned(tokens, 6, 0));
    result.m_box.y1 = OS::Unit(argSigned(tokens, 7, 0));
    result.m_bg = argUnsigned(tokens, 8, 0);
    result.m_bottomLeft.x = OS::Millipoint(argSigned(tokens, 9, 0));
    result.m_bottomLeft.y = OS::Millipoint(argSigned(tokens, 10, 0));
    result.m_offset.dx = OS::Unit(argSigned(tokens, 11, 0));
    result.m_offset.dy = OS::Unit(argSigned(tokens, 12, 0));
    result.m_size.width = OS::Unit(argSigned(tokens, 13, 0));
    result.m_size.height = OS::Unit(argSigned(tokens, 14, 0));
    result.m_transform.a = Draw::TransformUnit::fromRaw(argSigned(tokens, 15, 65536));
    result.m_transform.b = Draw::TransformUnit::fromRaw(argSigned(tokens, 16, 0));
    result.m_transform.c = Draw::TransformUnit::fromRaw(argSigned(tokens, 17, 0));
    result.m_transform.d = Draw::TransformUnit::fromRaw(argSigned(tokens, 18, 65536));

    return true;
}

static MyError addCapturedPageboxRect(CoreJobWS& job,
                                      const ReplayPageboxResult& result)
{
    Rect<OS::Unit> rect(result.m_offset.dx,
                        result.m_offset.dy,
                        result.m_offset.dx + result.m_size.width,
                        result.m_offset.dy + result.m_size.height);

    if (!job.addNewUserRect(result.m_rectId, rect, result.m_transform,
                            result.m_bottomLeft, result.m_bg))
        return MyError::OOM();

    return nullptr;
}

static MyError prepareCapturedPageboxSetup(ReplayState& replay)
{
    CoreJobWS& job = currentJob(replay);

    job.clearRectangles();
    if (replay.m_nextPageboxSetupResult < replay.m_pageboxResults.size()) {
        MyError err = addCapturedPageboxRect(job,
                                             replay.m_pageboxResults[replay.m_nextPageboxSetupResult]);
        if (err != nullptr)
            return err;

        replay.m_nextPageboxSetupResult++;
    }

    job.numberofpages++;

    return nullptr;
}

static std::string decodeCaptureString(const std::string& text)
{
    std::vector<uint8_t> bytes;
    decodeQuotedBytes(text, bytes);
    if (bytes.empty())
        return std::string();

    return std::string((const char*)&bytes[0], bytes.size());
}

static std::string replayPSFontName(const std::string& name)
{
    Font::Identifier identifier(Utils::StringView(name.data(), name.size()));
    const Utils::StringView fontName = identifier.locateName();
    if (fontName.isNull())
        return std::string("Courier");

    std::string out("RO_");
    for (size_t pos = 0; pos < fontName.length(); ++pos)
        out += fontName.data()[pos];

    size_t debugPos = out.find(".$.");
    if (debugPos != std::string::npos)
        out.erase(debugPos);
    if (out.size() > 6 && out.compare(out.size() - 6, 6, ".DEBUG") == 0)
        out.erase(out.size() - 6);
    if (out.size() > 11 && out.compare(out.size() - 11, 11, "Italiccript") == 0)
        out.erase(out.size() - 5);
    if (!out.empty() && out[out.size() - 1] == '$')
        out.erase(out.size() - 1);

    const Utils::StringView encoding = identifier.findField(Font::Identifier::Field_Encoding);
    if (!encoding.isNull()) {
        out += "_E";
        for (size_t pos = 0; pos < encoding.length(); ++pos) {
            char c = encoding.data()[pos];
            if (pos == 0 && c >= 'a' && c <= 'z')
                c = c - ('a' - 'A');
            out += c;
        }
    }

    return out;
}

static void addCapturedFontNameMap(ReplayState& replay, const std::string& name)
{
    std::string psName = replayPSFontName(name);
    (void)currentJob(replay).jobfontlist.addFont(Utils::CtrlStringView(name.c_str()),
                                                 Utils::CtrlStringView(psName.c_str()),
                                                 FontNameEntry::Word(PDriverMiscOp_PS_Font),
                                                 FontNameEntry::AddFlag_None);
}

static void preScanReplay(const std::vector<std::vector<std::string> >& lines,
                          ReplayState& replay)
{
    for (size_t i = 0; i < lines.size(); i++) {
        ReplayPageboxResult result;
        if (parseCapturedPageboxNextboxResult(lines[i], result))
            replay.m_pageboxResults.push_back(result);
    }
}

static std::vector<std::string> splitTokens(const std::string& line)
{
    std::vector<std::string> tokens;
    std::istringstream stream(line);
    std::string token;
    while (stream >> token)
        tokens.push_back(token);

    return tokens;
}

static std::string stripCaptureQuotes(const std::string& token)
{
    if (token.size() >= 2 && token[0] == '\'' && token[token.size() - 1] == '\'')
        return token.substr(1, token.size() - 2);

    return token;
}

static void addReplayFontNameMap(const char* riscosName,
                             const char* alienName,
                             uint32_t word)
{
    HostReplay_AddFontNameMap(riscosName, alienName, word);
}

static uint8_t hexNibble(char ch)
{
    if (ch >= '0' && ch <= '9')
        return (uint8_t)(ch - '0');
    if (ch >= 'a' && ch <= 'f')
        return (uint8_t)(ch - 'a' + 10);
    if (ch >= 'A' && ch <= 'F')
        return (uint8_t)(ch - 'A' + 10);
    return 0;
}

static std::string joinTokensFrom(const std::vector<std::string>& tokens, size_t first)
{
    std::string out;
    for (size_t i = first; i < tokens.size(); i++) {
        if (i != first)
            out += ' ';
        out += tokens[i];
    }
    return out;
}

static void decodeQuotedBytes(const std::string& text, std::vector<uint8_t>& out)
{
    size_t begin = 0;
    size_t end = text.size();
    if (begin < end && text[begin] == '\'')
        begin++;
    if (end > begin && text[end - 1] == '\'')
        end--;

    out.clear();
    for (size_t i = begin; i < end; i++) {
        unsigned char ch = (unsigned char)text[i];
        if (ch == '\\' && i + 1 < end) {
            char next = text[++i];
            if (next == 'x' && i + 2 < end) {
                uint8_t value = (uint8_t)((hexNibble(text[i + 1]) << 4) |
                                          hexNibble(text[i + 2]));
                out.push_back(value);
                i += 2;
            } else {
                out.push_back((uint8_t)next);
            }
        } else {
            out.push_back((uint8_t)ch);
        }
    }
}

static Sprite::Selector spriteSelectorFromPayload(const std::vector<uint8_t>& payload,
                                                  std::vector<uint8_t>& areaStorage)
{
    if (payload.size() < sizeof(Sprite::Header)) {
        areaStorage.clear();
        return Sprite::Selector(SpriteReason_SelectSprite, nullptr, nullptr);
    }

    uint32_t totalSize = (uint32_t)(sizeof(Sprite::Area) + payload.size());
    areaStorage.assign(totalSize, 0);
    Sprite::Area* area = (Sprite::Area*)areaStorage.data();
    area->size = totalSize;
    area->spriteCount = 1;
    area->first = sizeof(Sprite::Area);
    area->used = totalSize;

    Sprite::Header* header = (Sprite::Header*)(areaStorage.data() + area->first);
    memcpy(header, payload.data(), payload.size());
    if (header->next < sizeof(Sprite::Header) || header->next > payload.size())
        header->next = (uint32_t)payload.size();

    return Sprite::Selector(area, header);
}

static const Sprite::PixelRect* sourceRectFromTokens(const std::vector<std::string>& tokens,
                                                     size_t first,
                                                     Sprite::PixelRect& rect)
{
    if (argUnsigned(tokens, first, 0) == 0)
        return nullptr;

    rect.x0 = argSigned(tokens, first + 1, 0);
    rect.y0 = argSigned(tokens, first + 2, 0);
    rect.x1 = argSigned(tokens, first + 3, 0);
    rect.y1 = argSigned(tokens, first + 4, 0);
    return &rect;
}

static bool dispatch(const std::vector<std::string>& tokens,
                     uint32_t lineNumber,
                     ReplayState& replay)
{
    if (tokens.empty())
        return true;

    const std::string& op = tokens[0];
    MyError err = nullptr;

    if (op.compare(0, 6, "trace_") == 0) {
        replay.m_skipped++;
        return true;
    }

    if (replay.m_drawBlock != nullptr) {
        if (!collectDrawBlockLine(tokens, lineNumber, replay, err)) {
            replay.m_skipped++;
            return true;
        }
    } else if (isDrawBeginOp(op)) {
        err = ensureJob(replay);
        if (err == nullptr) {
            replay.m_drawBlock = new ReplayDrawBlock;
            if (replay.m_drawBlock == nullptr)
                err = MyError::OOM();
            else {
                replay.m_drawOp = op;
                replay.m_drawBeginTokens = tokens;
            }
        }
    } else if (op == "configure_init") {
        err = configure_init(replay.m_ws);
        if (err == nullptr) {
            HostReplay_RunCallbacks();
            replay.m_configured = true;
        }
    } else if (op == "configure_finalise") {
        if (replay.m_configured) {
            configure_finalise(replay.m_ws);
            replay.m_configured = false;
        }
    } else if (op == "configure_vetinfo") {
        size_t htoneIndex = (tokens.size() >= 8) ? 5 : 4;
        SetPDriverInfo info(argUnsigned(tokens, 1, 0),
                            argUnsigned(tokens, 2, 0),
                            (PDriverInfo::Features)argUnsigned(tokens, 3, 0),
                            nullptr,
                            argUnsigned(tokens, htoneIndex, 0),
                            argUnsigned(tokens, htoneIndex + 1, 0),
                            argUnsigned(tokens, htoneIndex + 2, 0));
        err = configure_vetinfo(info);
    } else if (op == "configure_makeerror") {
        err = ensureConfigured(replay);
        if (err == nullptr) {
            PDriverInfo::Features mask = (PDriverInfo::Features)argUnsigned(tokens, 1, 0);
            PDriverInfo::Features value = (PDriverInfo::Features)argUnsigned(tokens, 2, 0);
            PDriverInfo::Features features = (PDriverInfo::Features)argUnsigned(tokens, 3, 0);
            err = configure_makeerror(mask, value, features, replay.m_ws);
        }
    } else if (op == "configure_setprinter") {
        err = ensureConfigured(replay);
        if (err == nullptr)
            err = configure_setprinter(replay.m_ws);
    } else if (op == "configure_setdriver") {
        err = ensureConfigured(replay);
        if (err == nullptr) {
            OS::Regs regs;
            for (size_t i = 0; i < 6; ++i)
                regs[i] = argUnsigned(tokens, i + 1, 0);
            err = configure_setdriver(regs, replay.m_ws);
        }
    } else if (op == "managejob_allocate") {
        err = ensureConfigured(replay);
        if (err == nullptr && replay.m_ws.currentJob() == nullptr) {
            bool illustration = argUnsigned(tokens, 1, 1) != 0;
            err = allocateReplayJob(replay, illustration);
        }
    } else if (op == "managejob_init") {
        err = ensureConfigured(replay);
        if (err == nullptr && replay.m_ws.currentJob() == nullptr)
            err = allocateReplayJob(replay, false);
        if (err == nullptr) {
            err = managejob_init(nullptr, *replay.m_ws.currentJob());
            replay.m_jobFinalised = false;
        }
    } else if (op == "managejob_finalise") {
        err = ensureJob(replay);
        if (err == nullptr) {
            err = managejob_finalise(*replay.m_ws.currentJob());
            replay.m_jobFinalised = true;
        }
    } else if (op == "managejob_suspend") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = managejob_suspend(*replay.m_ws.currentJob());
    } else if (op == "managejob_resume") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = managejob_resume(*replay.m_ws.currentJob());
    } else if (op == "managejob_abort") {
        err = ensureJob(replay);
        if (err == nullptr) {
            /* In real use an abort discards the job.  For host replay, close
               the partially captured PDF so broken captures remain inspectable. */
            err = managejob_finalise(*replay.m_ws.currentJob());
            replay.m_jobFinalised = true;
        }
    } else if (op == "managejob_destroy") {
        if (replay.m_ws.currentJob() != nullptr) {
            managejob_destroy(replay.m_ws.currentJob());
            replay.m_ws.jobMgr().currentRef() = nullptr;
            replay.m_jobFinalised = true;
        }
    } else if (op == "pagebox_setup") {
        err = ensureJob(replay);
        if (err == nullptr) {
            int32_t copies = argSigned(tokens, 1, 1);
            uint32_t sequence = argUnsigned(tokens, 2, 0);
            err = prepareCapturedPageboxSetup(replay);
            if (err == nullptr)
                err = pagebox_setup(copies, sequence, nullptr, currentJob(replay));
        }
    } else if (op == "pagebox_nextbox" || op == "pagebox_nextbox_result") {
        if (op == "pagebox_nextbox_result")
            err = applyCapturedPageboxNextboxResult(tokens, replay);
        else {
            err = ensureJob(replay);
            if (err == nullptr) {
                uint32_t copies = argUnsigned(tokens, 1, 1);
                uint32_t rectId = 0;
                Rect<OS::Unit> box;
                err = pagebox_nextbox(copies, rectId, box, currentJob(replay));
            }
        }
    } else if (op == "pagebox_setmaxbox") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = pagebox_setmaxbox(currentJob(replay));
    } else if (op == "pagebox_cleartobg") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = pagebox_cleartobg(currentJob(replay));
    } else if (op == "pagebox_setnewbox") {
        err = ensureJob(replay);
        if (err == nullptr) {
            int32_t left = argSigned(tokens, 1, 0);
            int32_t bottom = argSigned(tokens, 2, 0);
            int32_t right = argSigned(tokens, 3, 0);
            int32_t top = argSigned(tokens, 4, 0);
            Rect<OS::Unit> box(left, bottom, right, top);
            err = pagebox_setnewbox(box, currentJob(replay));
        }
    } else if (op == "colour_setrealrgb") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t colour = argUnsigned(tokens, 1, 0);
            err = colour_setrealrgb(colour, currentJob(replay));
        }
    } else if (op == "colour_rgbtopixval") {
        err = ensureJob(replay);
        if (err == nullptr)
            (void)colour_rgbtopixval(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "colour_rgbtopixvalwide") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t value;
            uint8_t bytes;
            err = colour_rgbtopixvalwide(argUnsigned(tokens, 1, 0), value, bytes, currentJob(replay));
        }
    } else if (op == "plot_linebothends" || op == "plot_linestartonly" ||
               op == "plot_lineendonly" || op == "plot_linenoends" ||
               op == "plot_line" || op == "plot_point" || op == "plot_triangle" ||
               op == "plot_rectangle" || op == "plot_parallelogram" ||
               op == "plot_strokecircle" || op == "plot_fillcircle" ||
               op == "plot_strokearc" || op == "plot_fillchord" ||
               op == "plot_fillsector" || op == "plot_strokeellipse" ||
               op == "plot_fillellipse") {
        err = ensureJob(replay);
        if (err == nullptr) {
            Point<OS::Unit> p2(argSigned(tokens, 1, 0), argSigned(tokens, 2, 0));
            Point<OS::Unit> p1(argSigned(tokens, 3, 0), argSigned(tokens, 4, 0));
            Point<OS::Unit> p0(argSigned(tokens, 5, 0), argSigned(tokens, 6, 0));
            CoreJobWS& job = currentJob(replay);

            if (op == "plot_linebothends")
                err = plot_linebothends(p2, p1, p0, job);
            else if (op == "plot_linestartonly")
                err = plot_linestartonly(p2, p1, p0, job);
            else if (op == "plot_lineendonly")
                err = plot_lineendonly(p2, p1, p0, job);
            else if (op == "plot_linenoends")
                err = plot_linenoends(p2, p1, p0, job);
            else if (op == "plot_line")
                err = plot_line(p2, p1, p0, job);
            else if (op == "plot_point")
                err = plot_point(p2, p1, p0, job);
            else if (op == "plot_triangle")
                err = plot_triangle(p2, p1, p0, job);
            else if (op == "plot_rectangle")
                err = plot_rectangle(p2, p1, p0, job);
            else if (op == "plot_parallelogram")
                err = plot_parallelogram(p2, p1, p0, job);
            else if (op == "plot_strokecircle")
                err = plot_strokecircle(p2, p1, p0, job);
            else if (op == "plot_fillcircle")
                err = plot_fillcircle(p2, p1, p0, job);
            else if (op == "plot_strokearc")
                err = plot_strokearc(p2, p1, p0, job);
            else if (op == "plot_fillchord")
                err = plot_fillchord(p2, p1, p0, job);
            else if (op == "plot_fillsector")
                err = plot_fillsector(p2, p1, p0, job);
            else if (op == "plot_strokeellipse")
                err = plot_strokeellipse(p2, p1, p0, job);
            else if (op == "plot_fillellipse")
                err = plot_fillellipse(p2, p1, p0, job);
        }
    } else if (op == "plot_fillclipbox") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_fillclipbox(currentJob(replay));
    } else if (op == "plot_draw_start") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_draw_start((PlotDrawMode)argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "plot_draw_move") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_draw_move(Draw::Point(drawUnitArg(tokens, 1, 0),
                                             drawUnitArg(tokens, 2, 0)),
                                 currentJob(replay));
    } else if (op == "plot_draw_line") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_draw_line(Draw::Point(drawUnitArg(tokens, 1, 0),
                                             drawUnitArg(tokens, 2, 0)),
                                 currentJob(replay));
    } else if (op == "plot_draw_bezier") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_draw_bezier(Draw::Point(drawUnitArg(tokens, 1, 0),
                                               drawUnitArg(tokens, 2, 0)),
                                   Draw::Point(drawUnitArg(tokens, 3, 0),
                                               drawUnitArg(tokens, 4, 0)),
                                   Draw::Point(drawUnitArg(tokens, 5, 0),
                                               drawUnitArg(tokens, 6, 0)),
                                   currentJob(replay));
    } else if (op == "plot_draw_close") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_draw_close(currentJob(replay));
    } else if (op == "plot_draw_finish") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = plot_draw_finish((PlotDrawMode)argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "draw_boundaryonly") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = draw_boundaryonly(Draw::Path(), nullptr, drawUnitArg(tokens, 1, 0), currentJob(replay));
    } else if (op == "draw_interiornobdry" || op == "draw_interior" || op == "draw_interiorwithbdry") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t flags = argUnsigned(tokens, 1, 0);
            Draw::Unit flatness = drawUnitArg(tokens, 2, 0);
            CoreJobWS& job = currentJob(replay);
            if (op == "draw_interiornobdry")
                err = draw_interiornobdry(Draw::Path(), flags, nullptr, flatness, job);
            else if (op == "draw_interior")
                err = draw_interior(Draw::Path(), flags, nullptr, flatness, job);
            else
                err = draw_interiorwithbdry(Draw::Path(), flags, nullptr, flatness, job);
        }
    } else if (op == "draw_strokenobdry" || op == "draw_stroke" ||
               op == "draw_strokewithbdry") {
        err = ensureJob(replay);
        if (err == nullptr) {
            Draw::Unit flatness = drawUnitArg(tokens, 1, 0);
            Draw::Unit thickness = drawUnitArg(tokens, 2, 0);
            CoreJobWS& job = currentJob(replay);
            if (op == "draw_strokenobdry")
                err = draw_strokenobdry(Draw::Path(), nullptr, flatness, thickness, nullptr, nullptr, job);
            else if (op == "draw_stroke")
                err = draw_stroke(Draw::Path(), nullptr, flatness, thickness, nullptr, nullptr, job);
            else
                err = draw_strokewithbdry(Draw::Path(), nullptr, flatness, thickness, nullptr, nullptr, job);
        }
    } else if (op == "draw_thinstroke") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = draw_thinstroke(Draw::Path(), nullptr, drawUnitArg(tokens, 1, 0), nullptr, currentJob(replay));
    } else if (op == "sprite_put" || op == "sprite_mask") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t reason = argUnsigned(tokens, 1, 0);
            int32_t x = argSigned(tokens, 2, 0);
            int32_t y = argSigned(tokens, 3, 0);
            size_t scaleIndex = op == "sprite_put" ? 5 : 4;
            size_t payloadIndex = op == "sprite_put" ? 9 : 8;
            Sprite::PlotAction plotAction = (Sprite::PlotAction)argUnsigned(tokens, 4, 0);
            Sprite::ScaleFactor scale;
            scale.multiplierX = argUnsigned(tokens, scaleIndex, 1);
            scale.multiplierY = argUnsigned(tokens, scaleIndex + 1, 1);
            scale.divisorX = argUnsigned(tokens, scaleIndex + 2, 1);
            scale.divisorY = argUnsigned(tokens, scaleIndex + 3, 1);
            std::vector<uint8_t> spriteBytes;
            std::vector<uint8_t> areaStorage;
            decodeQuotedBytes(joinTokensFrom(tokens, payloadIndex), spriteBytes);
            Sprite::Selector sprite = spriteSelectorFromPayload(spriteBytes, areaStorage);
            CoreJobWS& job = currentJob(replay);
            SpritePlotBlock block(reason, sprite, Sprite::TransformFlag_None,
                                  plotAction, nullptr);
            if (op == "sprite_put") {
                err = sprite_put(block, Point<OS::Unit>(x, y), &scale, job);
            } else {
                block.plotAction = Sprite::PlotAction(OS::GCOLAction_Src);
                err = sprite_mask(block, Point<OS::Unit>(x, y), &scale, job);
            }
        }
    } else if (op == "sprite_plotmasktransformed_matrix" ||
               op == "sprite_plotspritetransformed_matrix") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t reason = argUnsigned(tokens, 1, 0);
            uint32_t flags = argUnsigned(tokens, 2, 0);
            Sprite::PlotAction plotAction = (Sprite::PlotAction)argUnsigned(tokens, 3, 0);
            Sprite::PixelRect rect;
            const Sprite::PixelRect* sourceRect = sourceRectFromTokens(tokens, 4, rect);

            Draw::Matrix matrix = argMatrix(tokens, 9);
            std::vector<uint8_t> spriteBytes;
            std::vector<uint8_t> areaStorage;
            decodeQuotedBytes(joinTokensFrom(tokens, 15), spriteBytes);
            Sprite::Selector sprite = spriteSelectorFromPayload(spriteBytes, areaStorage);
            CoreJobWS& job = currentJob(replay);
            TransformedSprite block(reason, sprite, (Sprite::TransformFlag)flags,
                                    plotAction, nullptr);
            block.sourceRect = sourceRect;
            block.matrix = matrix;
            err = sprite_plottransformed(block, job);
        }
    } else if (op == "sprite_plotmasktransformed_coords" ||
               op == "sprite_plotspritetransformed_coords") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t reason = argUnsigned(tokens, 1, 0);
            uint32_t flags = argUnsigned(tokens, 2, 0);
            Sprite::PlotAction plotAction = (Sprite::PlotAction)argUnsigned(tokens, 3, 0);
            Sprite::PixelRect rect;
            const Sprite::PixelRect* sourceRect = sourceRectFromTokens(tokens, 4, rect);
            Sprite::Coords coords;
            for (size_t i = 0; i < 4; i++) {
                coords[i].x = Draw::Unit::fromRaw(argSigned(tokens, 9 + i * 2, 0));
                coords[i].y = Draw::Unit::fromRaw(argSigned(tokens, 10 + i * 2, 0));
            }
            std::vector<uint8_t> spriteBytes;
            std::vector<uint8_t> areaStorage;
            decodeQuotedBytes(joinTokensFrom(tokens, 17), spriteBytes);
            Sprite::Selector sprite = spriteSelectorFromPayload(spriteBytes, areaStorage);
            CoreJobWS& job = currentJob(replay);
            TransformedSprite block(reason, sprite, (Sprite::TransformFlag)flags,
                                    plotAction, nullptr);
            block.sourceRect = sourceRect;
            block.coords = coords;
            err = sprite_plottransformed(block, job);
        }
    } else if (op == "vdu5_char") {
        err = ensureJob(replay);
        CoreJobWS& job = currentJob(replay);
        if (err == nullptr)
            err = vdu5_char((uint8_t)argUnsigned(tokens, 1, 0),
                            Point<OS::Unit>(argSigned(tokens, 2, 0),
                                            argSigned(tokens, 3, 0)),
                            job);
    } else if (op == "vdu5_delete") {
        err = ensureJob(replay);
        CoreJobWS& job = currentJob(replay);
        if (err == nullptr)
            err = vdu5_delete(Point<OS::Unit>(argSigned(tokens, 1, 0),
                                              argSigned(tokens, 2, 0)),
                              job);
    } else if (op == "vdu5_flush") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = vdu5_flush(currentJob(replay));
    } else if (op == "vdu5_changed") {
        err = ensureJob(replay);
        if (err == nullptr)
            vdu5_changed(currentJob(replay), argUnsigned(tokens, 1, 0));
    } else if (op == "font_map") {
        if (tokens.size() >= 4) {
            std::string riscosName = stripCaptureQuotes(tokens[2]);
            std::string alienName = stripCaptureQuotes(tokens[3]);
            addReplayFontNameMap(riscosName.c_str(),
                             alienName.c_str(),
                             argUnsigned(tokens, 1, 0));
        }
    } else if (op == "font_scan_advance") {
        std::string text = decodeCaptureString(joinTokensFrom(tokens, 5));
        HostReplay_AddGlyphAdvance(argUnsigned(tokens, 1, 0), argUnsigned(tokens, 2, 0),
                                    text.data(), text.size(),
                                    argSigned(tokens, 3, 0), argSigned(tokens, 4, 0));
    } else if (op == "font_state") {
        err = ensureJob(replay);
        if (err == nullptr && tokens.size() >= 14) {
            FontPaintState& fontPaint = replay.m_ws.fontPaint();
            fontPaint.m_font = (FontHandle)argUnsigned(tokens, 1, 0);
            fontPaint.m_flags = (Font::PaintFlag)argUnsigned(tokens, 2, 0);
            fontPaint.m_paintEndPosition.x = OS::Millipoint(argSigned(tokens, 3, 0));
            fontPaint.m_paintEndPosition.y = OS::Millipoint(argSigned(tokens, 4, 0));

            fontPaint.m_matrix = argFontMatrix(tokens, 5);

            std::string name = decodeCaptureString(joinTokensFrom(tokens, 13));
            HostReplay_SetFontDefn(fontPaint.m_font,
                                   name.c_str(),
                                   argSigned(tokens, 11, 12000),
                                   argSigned(tokens, 12, 12000),
                                   fontPaint.m_paintEndPosition.x.raw(),
                                   fontPaint.m_paintEndPosition.y.raw());
            addCapturedFontNameMap(replay, name);
        }
    } else if (op == "font_declare") {
        err = ensureJob(replay);
        if (err == nullptr) {
            std::string name = tokens.size() >= 2 ? decodeCaptureString(tokens[1]) : std::string();
            const char* namePtr = name == "<null>" ? nullptr : name.c_str();
            err = font_declare(namePtr, (DeclareFont_Flag)argUnsigned(tokens, tokens.size() - 1, 0), currentJob(replay));
        }
    } else if (op == "font_losefont") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_losefont(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_fontslost") {
        err = ensureJob(replay);
        if (err == nullptr)
            font_fontslost(currentJob(replay));
    } else if (op == "font_savecolours") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_savecolours(currentJob(replay));
    } else if (op == "font_stringstart") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t maxChars = 0;
            uint32_t passes = 0;
            err = font_stringstart(maxChars, passes, currentJob(replay));
        }
    } else if (op == "font_stringend") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_stringend(currentJob(replay));
    } else if (op == "font_passstart") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_passstart(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_passend") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_passend(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_paintchunk") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t length = argUnsigned(tokens, 1, 0);
            std::vector<uint8_t> chunk(length, 0);
            if (tokens.size() >= 6) {
                decodeQuotedBytes(joinTokensFrom(tokens, 5), chunk);
                length = (uint32_t)chunk.size();
            }
            HostReplay_SetFontPaintPosition(replay.m_ws.fontPaint().m_font,
                                            argSigned(tokens, 2, 0),
                                            argSigned(tokens, 3, 0));
            err = font_paintchunk(length ? &chunk[0] : nullptr,
                                  Point<OS::Millipoint>(argSigned(tokens, 2, 0),
                                                        argSigned(tokens, 3, 0)),
                                  length,
                                  argUnsigned(tokens, 4, 0),
                                  currentJob(replay));
        }
    } else if (op == "font_bg") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_bg(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_fg") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_fg(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_absbg") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_absbg(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_absfg") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_absfg(argUnsigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "font_coloffset") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_coloffset(argSigned(tokens, 1, 0), currentJob(replay));
    } else if (op == "jpeg_ctrans_handle") {
        err = ensureConfigured(replay);
        if (err == nullptr) {
            ColourTrans::Table32K table;
            err = jpeg_ctrans_handle(table, currentJob(replay));
        }
    } else if (op == "jpeg_plotscaled") {
        err = ensureJob(replay);
        if (err == nullptr) {
            std::vector<uint8_t> jpeg;
            decodeQuotedBytes(joinTokensFrom(tokens, 8), jpeg);
            Sprite::ScaleFactor scale;
            scale.multiplierX = argUnsigned(tokens, 4, 1);
            scale.multiplierY = argUnsigned(tokens, 5, 1);
            scale.divisorX = argUnsigned(tokens, 6, 1);
            scale.divisorY = argUnsigned(tokens, 7, 1);
            err = jpeg_plotscaled(jpeg.empty() ? nullptr : &jpeg[0],
                                  (uint32_t)jpeg.size(),
                                  argUnsigned(tokens, 3, 0),
                                  OS::Unit(argSigned(tokens, 1, 0)),
                                  OS::Unit(argSigned(tokens, 2, 0)),
                                  &scale,
                                  currentJob(replay));
        }
    } else if (op == "jpeg_plottransformed_matrix") {
        err = ensureJob(replay);
        if (err == nullptr) {
            std::vector<uint8_t> jpeg;
            decodeQuotedBytes(joinTokensFrom(tokens, 7), jpeg);

            Draw::Matrix matrix = argMatrix(tokens, 1);
            err = jpeg_plottransformed(jpeg.empty() ? nullptr : &jpeg[0],
                                       (uint32_t)jpeg.size(),
                                       matrix,
                                       currentJob(replay));
        }
    } else if (op == "jpeg_plottransformed_coords") {
        err = ensureJob(replay);
        if (err == nullptr) {
            std::vector<uint8_t> jpeg;
            decodeQuotedBytes(joinTokensFrom(tokens, 9), jpeg);
            Sprite::Coords coords;
            for (size_t i = 0; i < 4; i++) {
                coords[i].x = Draw::Unit::fromRaw(argSigned(tokens, 1 + i * 2, 0));
                coords[i].y = Draw::Unit::fromRaw(argSigned(tokens, 2 + i * 2, 0));
            }
            err = jpeg_plottransformed(jpeg.empty() ? nullptr : &jpeg[0],
                                       (uint32_t)jpeg.size(),
                                       coords,
                                       currentJob(replay));
        }
    } else if (op == "screendump_dump") {
        err = ensureConfigured(replay);
        if (err == nullptr)
            err = screendump_dump(argSigned(tokens, 1, 0));
    } else if (op == "picture_insert") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = picture_insert(0,
                                 nullptr,
                                 Point<OS::Unit>(argSigned(tokens, 1, 0),
                                                 argSigned(tokens, 2, 0)),
                                 Point<OS::Unit>(argSigned(tokens, 3, 0),
                                                 argSigned(tokens, 4, 0)),
                                 Point<OS::Unit>(argSigned(tokens, 5, 0),
                                                 argSigned(tokens, 6, 0)));
    } else if (op == "miscop_decode") {
        err = ensureJob(replay);
        if (err == nullptr) {
            OS::Regs args;
            for (size_t i = 2; i < tokens.size() && i <= 8; i++)
                args[i - 1] = argSigned(tokens, i, args[i - 1]);

            err = miscop_decode(argUnsigned(tokens, 1, 0), args, replay.m_ws);
        }
    } else {
        replay.m_skipped++;
        fprintf(stderr, "Skipping unknown op at line %u: %s\n", lineNumber, op.c_str());
        return true;
    }

    if (applyError(op.c_str(), lineNumber, err))
        return false;

    replay.m_dispatched++;
    return true;
}

int main(int argc, char** argv)
{
    if (argc != 2) {
        usage(argv[0]);
        return 1;
    }

    const char* tracePath = argv[1];
    std::ifstream input(tracePath);
    if (!input.is_open()) {
        fprintf(stderr, "Unable to open trace file: %s\n", tracePath);
        return 1;
    }

    static PDriverWS wsStorage(nullptr);

    // Install a hard-coded set of RISC OS to Postscript font mappings.
    // Capture files start when a job starts, and this needs to be before that.
    for (const auto& mapping : s_fontMappings) {
        MiscOp::addFont(mapping.riscos, mapping.alien,
                        FontNameEntry::Word(0), FontNameEntry::AddFlag_None);
    }

    ReplayState replay = {
        wsStorage,
        false,
        true,
        0,
        0,
        nullptr,
        std::string(),
        std::vector<std::string>(),
        std::vector<ReplayPageboxResult>(),
        0
    };

    std::string line;
    uint32_t lineNumber = 0;
    std::vector<std::vector<std::string> > lines;
    std::vector<uint32_t> lineNumbers;
    while (std::getline(input, line)) {
        lineNumber++;
        std::vector<std::string> rawTokens = splitTokens(line);
        if (!rawTokens.empty() && rawTokens[0] == "font_makeps_begin") {
            uint32_t flags = argUnsigned(rawTokens, 1, 0);
            std::string fontName = rawTokens.size() >= 3 ?
                                   decodeCaptureString(joinTokensFrom(rawTokens, 2)) :
                                   std::string();
            std::string body;
            bool foundEnd = false;
            while (std::getline(input, line)) {
                lineNumber++;
                if (line == "font_makeps_end" || line == "font_makeps_end\r") {
                    foundEnd = true;
                    break;
                }
                body += line;
                body += '\n';
            }
            if (!foundEnd) {
                fprintf(stderr, "Unterminated font_makeps block starting before line %u\n", lineNumber);
                return 1;
            }
            HostReplay_AddMakePSFont(fontName.c_str(),
                                     flags,
                                     body.data(),
                                     (uint32_t)body.size());
            continue;
        }
        if (line.empty())
            continue;
        if (line[0] == '#')
            continue;

        std::vector<std::string> tokens = rawTokens;
        if (tokens.empty())
            continue;

        lines.push_back(tokens);
        lineNumbers.push_back(lineNumber);
    }

    preScanReplay(lines, replay);

    for (size_t i = 0; i < lines.size(); i++) {
        if (!dispatch(lines[i], lineNumbers[i], replay))
            return 1;
    }

    if (replay.m_ws.currentJob() != nullptr) {
        if (!replay.m_jobFinalised)
            (void)managejob_finalise(*replay.m_ws.currentJob());
        managejob_destroy(replay.m_ws.currentJob());
        replay.m_ws.jobMgr().currentRef() = nullptr;
    }

    if (replay.m_configured)
        configure_finalise(replay.m_ws);

    if (replay.m_drawBlock != nullptr) {
        delete replay.m_drawBlock;
        replay.m_drawBlock = nullptr;
    }

    fprintf(stderr,
            "Replay complete: dispatched=%u skipped=%u\n",
            replay.m_dispatched,
            replay.m_skipped);
    return 0;
}

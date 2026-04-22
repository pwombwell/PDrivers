#include "Core/PDriver.h"

#include "Core/Device.h"
#include "Core/Job.h"
#include "Core/Workspace.h"

#include "RLib/Constants/Sprite.h"
#include "RLibX/ColourTrans.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

struct ReplayState
{
    CoreWS& m_ws;
    bool m_configured;
    uint32_t m_dispatched;
    uint32_t m_skipped;
};

// TODO(capture-replay): this dispatcher currently replays scalar arguments
// only. For faithful backend replay, integrate an asset catalog (sprites,
// JPEGs, etc) and route SWI-like queries via host shims.

static const FileHandle kReplayFile = 1;

static void usage(const char* argv0)
{
    fprintf(stderr, "Usage: %s <capture-trace>\n", argv0);
}

static bool parseSigned(const std::string& token, int32_t& out)
{
    char* end = nullptr;
    long long value = strtoll(token.c_str(), &end, 0);
    if (end == nullptr || *end != '\0')
        return false;

    out = (int32_t)value;
    return true;
}

static bool parseUnsigned(const std::string& token, uint32_t& out)
{
    char* end = nullptr;
    unsigned long long value = strtoull(token.c_str(), &end, 0);
    if (end == nullptr || *end != '\0')
        return false;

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

static MyError allocateReplayJob(ReplayState& replay)
{
    CoreJobWS* job = managejob_allocate(kReplayFile, false, replay.m_ws);
    if (job == nullptr)
        return MyError::OOM();

    replay.m_ws.jobMgr().currentRef() = job;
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

    err = allocateReplayJob(replay);
    if (err != nullptr)
        return err;

    return managejob_init(nullptr, *replay.m_ws.currentJob(), replay.m_ws);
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

static bool dispatch(const std::vector<std::string>& tokens,
                     uint32_t lineNumber,
                     ReplayState& replay)
{
    if (tokens.empty())
        return true;

    const std::string& op = tokens[0];
    MyError err = nullptr;

    if (op == "configure_init") {
        err = configure_init(replay.m_ws);
        if (err == nullptr)
            replay.m_configured = true;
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
            CoreSetDriverArgs args = {0, 0, 0, 0, 0};
            args.r1 = argUnsigned(tokens, 1, 0);
            args.r2 = argUnsigned(tokens, 2, 0);
            args.r3 = argUnsigned(tokens, 3, 0);
            args.r4 = argUnsigned(tokens, 4, 0);
            args.r5 = argUnsigned(tokens, 5, 0);
            err = configure_setdriver(args, replay.m_ws);
        }
    } else if (op == "managejob_allocate") {
        err = ensureConfigured(replay);
        if (err == nullptr && replay.m_ws.currentJob() == nullptr)
            err = allocateReplayJob(replay);
    } else if (op == "managejob_init") {
        err = ensureJob(replay);
    } else if (op == "managejob_finalise") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = managejob_finalise(replay.m_ws.currentJob(), replay.m_ws);
    } else if (op == "managejob_suspend") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = managejob_suspend(replay.m_ws.currentJob(), replay.m_ws);
    } else if (op == "managejob_resume") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = managejob_resume(replay.m_ws.currentJob(), replay.m_ws);
    } else if (op == "managejob_abort") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = managejob_abort(replay.m_ws.currentJob(), replay.m_ws);
    } else if (op == "pagebox_setup") {
        err = ensureJob(replay);
        if (err == nullptr) {
            int32_t copies = argSigned(tokens, 1, 1);
            uint32_t sequence = argUnsigned(tokens, 2, 0);
            err = pagebox_setup(copies, sequence, nullptr, currentJob(replay));
        }
    } else if (op == "pagebox_nextbox") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t copies = argUnsigned(tokens, 1, 1);
            uint32_t rectId = 0;
            Rect<OS::Unit> box;
            err = pagebox_nextbox(copies, rectId, box, currentJob(replay));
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
            uint32_t value = 0;
            uint32_t bytes = 0;
            colour_rgbtopixvalwide(argUnsigned(tokens, 1, 0), &value, &bytes, currentJob(replay));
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
            OS::GCOLAction gcol = (OS::GCOLAction)argUnsigned(tokens, 4, 0);
            CoreJobWS& job = currentJob(replay);
            // TODO(capture-replay): replace synthetic selector with one backed
            // by captured sprite assets and shimmed OS_SpriteOp queries.
            Sprite::Selector sprite(SpriteReason_SelectSprite, nullptr, nullptr);
            if (op == "sprite_put")
                err = sprite_put(reason, sprite, Point<OS::Unit>(x, y), gcol, nullptr, nullptr, job);
            else
                err = sprite_mask(reason, sprite, Point<OS::Unit>(x, y), nullptr, job);
        }
    } else if (op == "sprite_plotmasktransformed" || op == "sprite_plotspritetransformed") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t reason = argUnsigned(tokens, 1, 0);
            uint32_t flags = argUnsigned(tokens, 2, 0);
            uint32_t gcol = argUnsigned(tokens, 3, 0);
            CoreJobWS& job = currentJob(replay);
            // TODO(capture-replay): reconstruct captured source rectangles and
            // matrices/coords instead of passing nullptr placeholders.
            Sprite::Selector sprite(SpriteReason_SelectSprite, nullptr, nullptr);
            Draw::Matrix matrix = Draw::Matrix::identity();
            if (op == "sprite_plotmasktransformed")
                err = sprite_plotmasktransformed(reason, sprite, flags, nullptr, gcol, matrix, job);
            else
                err = sprite_plotspritetransformed(reason, sprite, flags, nullptr, gcol, matrix, nullptr, job);
        }
    } else if (op == "vdu5_char") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = vdu5_char((uint8_t)argUnsigned(tokens, 1, 0),
                            Point<OS::Unit>(argSigned(tokens, 2, 0),
                                            argSigned(tokens, 3, 0)),
                            replay.m_ws);
    } else if (op == "vdu5_delete") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = vdu5_delete(Point<OS::Unit>(argSigned(tokens, 1, 0),
                                              argSigned(tokens, 2, 0)),
                              replay.m_ws);
    } else if (op == "vdu5_flush") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = vdu5_flush(currentJob(replay));
    } else if (op == "vdu5_changed") {
        err = ensureJob(replay);
        if (err == nullptr)
            vdu5_changed(currentJob(replay), argUnsigned(tokens, 1, 0));
    } else if (op == "font_declare") {
        err = ensureJob(replay);
        if (err == nullptr)
            err = font_declare("ReplayFont", argUnsigned(tokens, 1, 0), currentJob(replay));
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
            err = font_stringstart(&maxChars, &passes, currentJob(replay));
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
            ColourTrans::Block table;
            err = jpeg_ctrans_handle(table, replay.m_ws);
        }
    } else if (op == "jpeg_plotscaled") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t length = argUnsigned(tokens, 3, 0);
            // TODO(capture-replay): load captured JPEG payload by asset ID.
            std::vector<uint8_t> jpeg(length, 0);
            err = jpeg_plotscaled(length ? &jpeg[0] : nullptr,
                                  length,
                                  argUnsigned(tokens, 4, 0),
                                  OS::Unit(argSigned(tokens, 1, 0)),
                                  OS::Unit(argSigned(tokens, 2, 0)),
                                  nullptr,
                                  replay.m_ws);
        }
    } else if (op == "jpeg_plottransformed") {
        err = ensureJob(replay);
        if (err == nullptr) {
            uint32_t length = argUnsigned(tokens, 2, 0);
            // TODO(capture-replay): load captured JPEG payload by asset ID.
            std::vector<uint8_t> jpeg(length, 0);
            Draw::Matrix matrix = Draw::Matrix::identity();
            err = jpeg_plottransformed(length ? &jpeg[0] : nullptr,
                                       length,
                                       matrix,
                                       replay.m_ws);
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
            _kernel_swi_regs args = {{0}};
            for (size_t i = 2; i < tokens.size() && i <= 8; i++)
                args.r[i - 1] = argSigned(tokens, i, args.r[i - 1]);

            err = miscop_decode(argUnsigned(tokens, 1, 0), &args, replay.m_ws);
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

    PDriverWS& wsStorage = PDriverWS::instance();

    ReplayState replay = {
        wsStorage,
        false,
        0,
        0
    };

    std::string line;
    uint32_t lineNumber = 0;
    while (std::getline(input, line)) {
        lineNumber++;
        if (line.empty())
            continue;
        if (line[0] == '#')
            continue;

        std::vector<std::string> tokens = splitTokens(line);
        if (tokens.empty())
            continue;

        if (!dispatch(tokens, lineNumber, replay))
            return 1;
    }

    if (replay.m_ws.currentJob() != nullptr) {
        (void)managejob_finalise(replay.m_ws.currentJob(), replay.m_ws);
        managejob_destroy(replay.m_ws.currentJob());
        replay.m_ws.jobMgr().currentRef() = nullptr;
    }

    if (replay.m_configured)
        configure_finalise(replay.m_ws);

    fprintf(stderr,
            "Replay complete: dispatched=%u skipped=%u\n",
            replay.m_dispatched,
            replay.m_skipped);
    return 0;
}

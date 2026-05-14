#include "Core/PDriver.h"

#include "AcornFont/AcornFontFace.h"
#include "PDFFont/CIDSubset.h"
#include "GlobalWS.h"
#include "JobWS.h"
#include "Output.h"
#include "PDF/FontRecord.h"
#include "Private.h"

#include "RLibX/Utils/String.h"

#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static bool reportError(const char* step, MyError err)
{
    if (err == nullptr)
        return false;

    fprintf(stderr,
            "PDF smoke error in %s: %d %s\n",
            step,
            err.errnum(),
            err.message());
    return true;
}

static bool copySmokeGlyphPath(const AcornFont::GlyphPath& path,
                               AcornFont::Glyph& glyph)
{
    for (uint32_t i = 0; i < path.count(); ++i) {
        const AcornFont::GlyphPathOp& op = path.op(i);
        switch (op.type) {
        case AcornFont::GlyphPathOp_MoveTo:
            if (!glyph.path().moveTo(op.p1.x, op.p1.y))
                return false;
            break;
        case AcornFont::GlyphPathOp_LineTo:
            if (!glyph.path().lineTo(op.p1.x, op.p1.y))
                return false;
            break;
        case AcornFont::GlyphPathOp_CurveTo:
            if (!glyph.path().curveTo(op.p1.x, op.p1.y,
                                      op.p2.x, op.p2.y,
                                      op.p3.x, op.p3.y))
                return false;
            break;
        case AcornFont::GlyphPathOp_ClosePath:
            if (!glyph.path().closePath())
                return false;
            break;
        }
    }

    return true;
}

static bool addSmokeGlyphToSubset(const AcornFont::AcornFontFace& fontFace,
                                  uint32_t sourceCode,
                                  uint8_t subsetCode,
                                  const char* name,
                                  uint16_t sid,
                                  AcornFont::Subset& subset)
{
    AcornFont::GlyphMetrics metrics;
    AcornFont::GlyphPath path;
    if (!fontFace.readGlyphPath(sourceCode, metrics, path))
        return false;

    AcornFont::Glyph* glyph = subset.addGlyph(subsetCode, name, sid, metrics);
    if (glyph == nullptr)
        return false;

    return copySmokeGlyphPath(path, *glyph);
}

static bool addSmokeGlyphToCIDSubset(const AcornFont::AcornFontFace& fontFace,
                                     uint32_t sourceCode,
                                     uint16_t cid,
                                     uint32_t unicode,
                                     PDFFont::CIDSubset& subset)
{
    AcornFont::GlyphMetrics metrics;
    AcornFont::GlyphPath path;
    if (!fontFace.readGlyphPath(sourceCode, metrics, path))
        return false;

    AcornFont::Glyph* glyph = subset.addGlyph(cid, unicode, metrics);
    if (glyph == nullptr)
        return false;

    return copySmokeGlyphPath(path, *glyph);
}

static MyError outputSmokePage(JobWS& job, PDF::FontRecord* font, uint8_t code)
{
    Output& output(job.output());
    MyError err;

    if ((err = output.str("BT\n/F")) != nullptr)
        return err;
    if ((err = output.num(font->resourceId())) != nullptr)
        return err;
    if ((err = output.str(" 120 Tf\n")) != nullptr)
        return err;
    if ((err = output.str("1 0 0 1 180 900 Tm\n")) != nullptr)
        return err;
    if ((err = output.str("(\\")) != nullptr)
        return err;
    if ((err = output.str('0' + (code >> 6))) != nullptr)
        return err;
    if ((err = output.str('0' + ((code >> 3) & 0x7))) != nullptr)
        return err;
    if ((err = output.str('0' + (code & 0x7))) != nullptr)
        return err;
    if ((err = output.str(") Tj\n")) != nullptr)
        return err;

    return output.str("ET\n");
}

static MyError outputSmokeCIDPage(JobWS& job, PDF::FontRecord* font, uint16_t cid)
{
    Output& output(job.output());
    MyError err;
    uint8_t high = (uint8_t)(cid >> 8);
    uint8_t low = (uint8_t)cid;

    if ((err = output.str("BT\n/F")) != nullptr)
        return err;
    if ((err = output.num(font->resourceId())) != nullptr)
        return err;
    if ((err = output.str(" 120 Tf\n")) != nullptr)
        return err;
    if ((err = output.str("1 0 0 1 180 900 Tm\n")) != nullptr)
        return err;
    if ((err = output.str("(\\")) != nullptr)
        return err;
    if ((err = output.str('0' + (high >> 6))) != nullptr)
        return err;
    if ((err = output.str('0' + ((high >> 3) & 0x7))) != nullptr)
        return err;
    if ((err = output.str('0' + (high & 0x7))) != nullptr)
        return err;
    if ((err = output.str("\\")) != nullptr)
        return err;
    if ((err = output.str('0' + (low >> 6))) != nullptr)
        return err;
    if ((err = output.str('0' + ((low >> 3) & 0x7))) != nullptr)
        return err;
    if ((err = output.str('0' + (low & 0x7))) != nullptr)
        return err;
    if ((err = output.str(") Tj\n")) != nullptr)
        return err;

    return output.str("ET\n");
}

int main(int argc, char** argv)
{
    const char* path = (argc > 1) ? argv[1] : "/private/tmp/pdriverpdf-font-smoke.pdf";
    const char* fontDirectory = (argc > 2) ? argv[2] : nullptr;
    bool cidMode = (argc > 3) && (strcmp(argv[3], "cid") == 0);
    int fd = open(path, O_CREAT | O_TRUNC | O_WRONLY, 0666);
    if (fd < 0) {
        perror(path);
        return 1;
    }

    PDriverWS ws(nullptr);
    JobWS job(fd, false, ws);
    MyError err;

    if (reportError("pdf_begin_document", pdf_begin_document(job, "Type1C smoke"))) {
        close(fd);
        return 1;
    }

    PDF::FontRecord* font = nullptr;
    PDF::Type1CFontRecord* type1CFont = nullptr;
    PDF::CIDType0CFontRecord* cidFont = nullptr;
    uint8_t smokeCode = 'A';
    uint16_t smokeCID = 'A';
    if (cidMode && argc > 4)
        smokeCID = (uint16_t)strtoul(argv[4], nullptr, 0);

    if (fontDirectory != nullptr) {
        AcornFont::AcornFontFace fontFace;
        if (!fontFace.load(fontDirectory)) {
            fprintf(stderr, "Unable to load RISC OS font from %s\n", fontDirectory);
            close(fd);
            return 1;
        }

        if (cidMode) {
            Utils::String fontName;
            if (!fontName.init("RiscosCID")) {
                close(fd);
                return 1;
            }

            err = job.m_pdfDocument.registerDynamicCIDType0CFont(fontName, cidFont);
            if (reportError("registerDynamicCIDType0CFont", err)) {
                close(fd);
                return 1;
            }
            font = cidFont;

            if (!addSmokeGlyphToCIDSubset(fontFace, 'A', smokeCID, 'A', cidFont->subset())) {
                fprintf(stderr, "Unable to read glyph A from %s\n", fontDirectory);
                close(fd);
                return 1;
            }
        } else {
            smokeCode = 'A';

            Utils::String fontName;
            if (!fontName.init("RiscosA")) {
                close(fd);
                return 1;
            }

            err = job.m_pdfDocument.registerDynamicType1CFont(fontName,
                                                              PDF::FontEncoding_WinAnsi,
                                                              type1CFont);
            if (reportError("registerDynamicType1CFont", err)) {
                close(fd);
                return 1;
            }
            font = type1CFont;

            if (!addSmokeGlyphToSubset(fontFace, 'A', smokeCode, "A", 391, type1CFont->subset())) {
                fprintf(stderr, "Unable to read glyph A from %s\n", fontDirectory);
                close(fd);
                return 1;
            }
        }
    }

    Rect<PDF::Point> mediaBox(PDF::Point(0),
                              PDF::Point(0),
                              PDF::Point(612000),
                              PDF::Point(792000));
    if (reportError("pdf_begin_page", pdf_begin_page(mediaBox, job))) {
        close(fd);
        return 1;
    }

    err = cidMode ? outputSmokeCIDPage(job, font, smokeCID) :
                    outputSmokePage(job, font, smokeCode);
    if (reportError("outputSmokePage", err)) {
        close(fd);
        return 1;
    }

    if (reportError("pdf_end_page", pdf_end_page(job))) {
        close(fd);
        return 1;
    }

    if (reportError("pdf_end_document", pdf_end_document(job))) {
        close(fd);
        return 1;
    }

    if (close(fd) < 0) {
        perror("close");
        return 1;
    }

    printf("%s\n", path);
    return 0;
}

#ifndef PDRIVERPDF_JOBWS_H
#define PDRIVERPDF_JOBWS_H

#include <stdint.h>

#include "PDriverPDF.h"

#include "Core/Job.h"

#include "Common/Font.h"
#include "PDriverPDF/Records.h"

/* PDriverPDF.JobWS -> C */

struct JobWS : public CoreJobWS
{
public:
    // 'pixelvalues' table (allocated immediately following this.
    uint32_t* getPixelValuesTable() const { return (uint32_t*)((uint8_t*)this + sizeof(*this)); }

public:
    UserRectangle *currentrect;

    /* Job level bounding box: left, bottom, right, top. */
    int32_t jobboundingbox[4];

#if PSCoordSpeedUps
    uint32_t realcolour;
#endif

    /* Current colour stack. */
    uint32_t *currentcolptr;
    uint32_t currentcols[7];

#if PSTextSpeedUps
    FontHandle* currentfontptr;
    FontHandle currentfonts[7];
#endif

    /* Current font colour settings. */
    uint32_t absfontcols;
    uint32_t bgfontrgb;
    uint32_t fgfontrgb;
    uint32_t bgfontgcol;
    uint32_t fgfontgcol;
    uint32_t fgfontoff;

    /* Checkpoint font colour settings. */
    uint32_t absfontcols2;
    uint32_t bgfontrgb2;
    uint32_t fgfontrgb2;
    uint32_t bgfontgcol2;
    uint32_t fgfontgcol2;
    uint32_t fgfontoff2;

    /* Start position of current VDU 5 string. */
    int32_t startofvdu5str[2];

    /* VDU 5 chars defined table. */
    uint32_t vducharsdefined[7];
    uint8_t vduchardata[256][8];

#if PSCoordSpeedUps
    uint32_t coordsystem;
    int32_t coordscaleX;
    int32_t coordscaleY;
#endif

    /* Declared fonts list head. */
    DeclaredFontList declaredfonts;

    /* Job flags. */
    uint8_t jobusectrld;
    uint8_t jobverbose;
    uint8_t jobaccents;
    uint8_t jobclipped;
    uint8_t jobbaseclip;
    uint8_t joblevel2;
    uint8_t sendprologue;
    uint8_t _pad_flags[1];

    /* Source clipping offsets. */
    int32_t sourceclip_x;
    int32_t sourceclip_y;

    /* Font handle -> PostScript name mapping. */
    uint32_t fontmapping[256];

    /* ---- PDF output state ---- */
    uint32_t pdf_file_offset;
    uint32_t pdf_next_obj;
    uint32_t pdf_obj_offsets_cap;
    uint32_t pdf_obj_offsets_count;
    uint32_t *pdf_obj_offsets;

    uint32_t pdf_pages_obj;
    uint32_t pdf_catalog_obj;
    uint32_t pdf_resources_obj;

    uint32_t pdf_pages_cap;
    uint32_t pdf_pages_count;
    uint32_t *pdf_pages;

    uint32_t pdf_current_page_obj;
    uint32_t pdf_current_contents_obj;
    uint32_t pdf_current_length_obj;
    uint32_t pdf_current_stream_length;
    uint8_t pdf_stream_open;
    uint8_t pdf_in_content;
    uint8_t pdf_in_page;
    uint8_t _pad_pdf_flags;

    int32_t pdf_page_left;
    int32_t pdf_page_bottom;
    int32_t pdf_page_right;
    int32_t pdf_page_top;

    PdfFontRecordList pdf_font_list;
    uint32_t pdf_font_next_resource_id;
    PdfImageRecordList pdf_image_list;
};

inline JobWS& toJobWS(CoreJobWS& coreJobWS) {
    return (JobWS&)coreJobWS;
}

inline const JobWS& toJobWS(const CoreJobWS& coreJobWS) {
    return (JobWS&)coreJobWS;
}

#endif

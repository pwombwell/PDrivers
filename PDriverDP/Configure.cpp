#include "Core/PDriver.h"
#include "Configure.h"

#include "GlobalWS.h"
#include "PDriverDP.h"
#include "Private.h"

#include "Core/Job.h"
#include "Core/MsgCode.h"
#include "Core/OS.h"
#include "Core/Workspace.h"

#include "RLib/Error.h"

#include <string.h>

/* Error blocks from assembler. */
MAKE_INTERNAT_ERROR_BLOCK(PrintBadSetPrinter, "NoPDSet")
MAKE_INTERNAT_ERROR_BLOCK(PrintOverflow, "BufOFlo")
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoColour);
MAKE_INTERNAT_ERROR_BLOCK(PrintBadFeatures, "BadFeat")
MAKE_INTERNAT_ERROR_BLOCK(PDumperBadStrip, "BadStrp")

DECLARE_INTERNAT_ERROR_BLOCK(PrintNoScreenDump);
DECLARE_INTERNAT_ERROR_BLOCK(PrintBadTransform);
DECLARE_INTERNAT_ERROR_BLOCK(PrintNoIncludedFiles);

extern const uint32_t PDriverInfo_TransformedSprites;
extern const uint32_t PDriverInfo_TransformedFonts;
extern const uint32_t PDriverInfo_MiscOp;
extern const uint32_t PDriverInfo_SetDevice;
extern const uint32_t PDriverInfo_DrawPageFlags;

extern const uint32_t Service_PDumperStarting;
extern const uint32_t Service_PDumperDying;

CoreWS *g_pdriverdp_ws = nullptr;

static void config_callback(void) {
    // FIXME: cmhg callback
    XOS_ServiceCall(Service_PDumperStarting);
}

static const uint8_t setdriver_table[] = {
    15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 26, 27, 28, 29, 30, 31, 32, 33, 48, 255
};

static const char title_string[] = "PDriverDP";

_kernel_oserror *configure_init(CoreWS& ws) {
    PDriverWS *dp_ws = (PDriverWS *)&ws;

    dp_ws->printer_pdumper_pointer = 0;
    dp_ws->printer_stringblocksize = 0;
    dp_ws->pdumper_list.init();
    dp_ws->pending_info_flag = 0;
    dp_ws->pending_pdumper_command[0] = 0;
    dp_ws->printer_pdumper_number = (uint32_t)-1;

    g_pdriverdp_ws = &ws;
    (void)XOS_AddCallBack((void *)config_callback, Service_PDumperStarting);

    ws.globalInfo.pixelResX = 120;
    ws.globalInfo.pixelResY = 180;
    const int features = PDriverInfo::Plotting_TransformedSprites |
                         PDriverInfo::Plotting_TransformedFonts |
                         PDriverInfo::Plotting_DrawPageFlags |
                         PDriverInfo::Features_MiscOp |
                         PDriverInfo::Features_SetDevice;
    ws.globalInfo.features = PDriverInfo::Features(features);
    ws.globalInfo.printerName = nullptr;
    ws.globalInfo.htoneResX = 120;
    ws.globalInfo.htoneResY = 180;
    ws.globalInfo.printer = nullptr;

    ws.pageSize.width = 594960;
    ws.pageSize.height = 841920;
    ws.pageSize.leftX = 17280;
    ws.pageSize.bottomY = 72000 / 2;
    ws.pageSize.rightX = 577680;
    ws.pageSize.topY = 841920 - 36000;

    dp_ws->printer_dump_depth = 24;
    dp_ws->printer_interlace = 0;
    dp_ws->printer_x_interlace = 0;
    dp_ws->printer_passes_per_line = 255;

    return nullptr;
}

void configure_finalise(CoreWS& ws) {
    PDriverWS *dp_ws = (PDriverWS *)&ws;

    XOS_ServiceCall(Service_PDumperDying);

    if (dp_ws->printer_stringblocksize != 0) {
        void *block = (void *)(uintptr_t)dp_ws->printer_stringblockptr;
        (void)rma_free(block);
        dp_ws->printer_stringblocksize = 0;
        dp_ws->printer_stringblockptr = nullptr;
    }

    (void)dp_ws->pdumper_list.empty();
    if (g_pdriverdp_ws == &ws) {
        g_pdriverdp_ws = nullptr;
    }
}

_kernel_oserror *configure_vetinfo(int* regs)
{
#if !Libra1
    if (regs && (regs[3] & 1u) != 0u) {
        if (!g_pdriverdp_ws) {
            return nullptr;
        }
        return LookupError(*g_pdriverdp_ws, ErrorBlock_PrintNoColour, title_string);
    }
#else
    UNUSED(regs);
#endif

    return nullptr;
}

_kernel_oserror *configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreWS& ws) {
    (void)mask;
    uint32_t mismatch = value ^ features;

    mismatch &= ~0x6u;          /* ignore colour restrictions */
    mismatch &= ~0x700u;        /* ignore plot capability */

    if ((mismatch & ~0xE00u) == 0) {
        return nullptr;
    }

    /* Skip bits that should not raise errors. */
    mismatch &= ~0x6u;
    mismatch &= ~0x700u;

    if (mismatch == 0) {
        return nullptr;
    }

    int bit = 0;
    while (((mismatch >> bit) & 1u) == 0u && bit < 31) {
        bit++;
    }

    const ErrorView* table[32] = {
        (ErrorView*)&ErrorBlock_PrintNoColour,   /* bit 0 */
        nullptr,                        /* bit 1 */
        nullptr,                        /* bit 2 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 3 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 4 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 5 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 6 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 7 */
        nullptr,                        /* bit 8 */
        nullptr,                        /* bit 9 */
        nullptr,                        /* bit 10 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 11 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 12 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 13 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 14 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 15 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 16 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 17 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 18 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 19 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 20 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 21 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 22 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,/* bit 23 */
        (ErrorView*)&ErrorBlock_PrintNoScreenDump,   /* bit 24 */
        (ErrorView*)&ErrorBlock_PrintBadTransform,   /* bit 25 */
        (ErrorView*)&ErrorBlock_PrintNoIncludedFiles,/* bit 26 */
        nullptr,                            /* bit 27 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,    /* bit 28 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,    /* bit 29 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures,    /* bit 30 */
        (ErrorView*)&ErrorBlock_PrintBadFeatures     /* bit 31 */
    };

    const ErrorView *err_block = table[bit];
    if (!err_block) {
        return nullptr;
    }
    return LookupError(ws, *err_block, title_string);
}

_kernel_oserror *configure_setprinter(CoreWS& ws) {
    return LookupSingle(ws, ErrorBlock_PrintBadSetPrinter);
}

_kernel_oserror *configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreWS& ws) {
    if (!args) {
        return nullptr;
    }

    PDriverWS *dp_ws = (PDriverWS *)&ws;

    uint32_t pdumper_number = args->r1;
    const char *command = (const char *)(uintptr_t)args->r2;
    const uint8_t *pdumper_data = (const uint8_t *)(uintptr_t)args->r3;
    const uint8_t *config_block = (const uint8_t *)(uintptr_t)args->r4;

    dp_ws->printer_configureword = args->r5;

    if (config_block) {
        memcpy(&dp_ws->printer_dump_depth, config_block, 256);
    }

    /* Accumulate extended dump string lengths. */
    uint8_t *base = &dp_ws->printer_dump_depth;
    uint32_t total_len = 0;
    for (size_t i = 0; i < sizeof(setdriver_table); ++i) {
        uint8_t offset = setdriver_table[i];
        if (offset == 255) {
            break;
        }
        uint8_t entry = base[offset];
        if (entry == 0) {
            continue;
        }
        uint32_t str_off = (uint32_t)entry + dp_data_dlm;
        if (base[str_off] != 0) {
            continue;
        }
        uint32_t len3 = (*(uint32_t *)(base + str_off)) >> 8;
        total_len += len3;
    }

    if (total_len != 0) {
            if (total_len > dp_ws->printer_stringblocksize) {
                if (dp_ws->printer_stringblocksize != 0) {
                (void)rma_free((const void *)(uintptr_t)dp_ws->printer_stringblockptr);
                }
                void *block;
                _kernel_oserror *err = rma_claim(total_len, block);
                if (err) {
                    return err;
                }
            dp_ws->printer_stringblockptr = (uint32_t)(uintptr_t)block;
                dp_ws->printer_stringblocksize = total_len;
            }

        uint8_t *dest = (uint8_t *)(uintptr_t)dp_ws->printer_stringblockptr;
        for (size_t i = 0; i < sizeof(setdriver_table); ++i) {
            uint8_t offset = setdriver_table[i];
            if (offset == 255) {
                break;
            }
            uint8_t entry = base[offset];
            if (entry == 0) {
                continue;
            }
            uint32_t str_off = (uint32_t)entry + dp_data_dlm;
            if (base[str_off] != 0) {
                continue;
            }
            uint32_t word = *(uint32_t *)(base + str_off);
            uint32_t len3 = word >> 8;
            uint32_t *src_ptr = (uint32_t *)(base + str_off + 4);
            const uint8_t *src = (const uint8_t *)(uintptr_t)(*src_ptr);
            *src_ptr = (uint32_t)(uintptr_t)dest;
            if (src && len3) {
                memcpy(dest, src, len3);
                dest += len3;
            }
        }
    }

    /* Look for the requested PDumper in the list. */
    PDumperRecord *pdumper = dp_ws->pdumper_list.head();
    while (pdumper) {
        if (pdumper->number == pdumper_number) {
            break;
        }
        pdumper = pdumper->next();
    }

    if (pdumper) {
        dp_ws->printer_pdumper_number = pdumper_number;
        dp_ws->printer_pdumper_pointer = (uint32_t)(uintptr_t)pdumper;

        PDumperCall call = {0};
        call.r1 = pdumper_number;
        call.r2 = (uint32_t)(uintptr_t)command;
        call.r3 = (uint32_t)(uintptr_t)pdumper_data;
        call.r4 = (uint32_t)(uintptr_t)config_block;
        call.r5 = dp_ws->printer_configureword;

        _kernel_oserror *err = CallPDumper(ws, PDumperReason_SetDriver, &call);
        dp_ws->pending_info_flag = 0;
        return err;
    }

    dp_ws->printer_pdumper_number = pdumper_number;
    dp_ws->printer_pdumper_pointer = 0;
    dp_ws->pending_info_flag = (uint32_t)-1;

    if (command) {
        size_t i = 0;
        for (; i < sizeof(dp_ws->pending_pdumper_command); ++i) {
            char ch = command[i];
            if (ch < 32 || ch == '\0') {
                dp_ws->pending_pdumper_command[i] = 0;
                break;
            }
            dp_ws->pending_pdumper_command[i] = (uint8_t)ch;
        }
        if (i >= sizeof(dp_ws->pending_pdumper_command)) {
            return LookupSingle(ws, ErrorBlock_PrintOverflow);
        }
    } else {
        dp_ws->pending_pdumper_command[0] = 0;
    }

    if (pdumper_data) {
        memcpy(dp_ws->pending_info_data, pdumper_data, sizeof(dp_ws->pending_info_data));
    }

    return nullptr;
}

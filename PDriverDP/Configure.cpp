#include "PDriverDP/Configure.h"

#include <string.h>

#include "Core/MsgCode.h"
#include "Core/PDriver.h"
#include "Core/OS.h"
#include "PDriverDP/GlobalWS.h"
#include "PDriverDP/PDriverDP.h"
#include "PDriverDP/Private.h"

/* Error blocks from assembler. */
extern const _kernel_oserror ErrorBlock_PrintBadSetPrinter;
extern const _kernel_oserror ErrorBlock_PrintOverflow;
extern const _kernel_oserror ErrorBlock_PrintNoColour;
extern const _kernel_oserror ErrorBlock_PrintBadFeatures;
extern const _kernel_oserror ErrorBlock_PrintNoScreenDump;
extern const _kernel_oserror ErrorBlock_PrintBadTransform;
extern const _kernel_oserror ErrorBlock_PrintNoIncludedFiles;
extern const _kernel_oserror ErrorBlock_PDumperUndeclared;

extern const uint32_t PDriverInfo_TransformedSprites;
extern const uint32_t PDriverInfo_TransformedFonts;
extern const uint32_t PDriverInfo_MiscOp;
extern const uint32_t PDriverInfo_SetDevice;
extern const uint32_t PDriverInfo_DrawPageFlags;

extern const uint32_t Service_PDumperStarting;
extern const uint32_t Service_PDumperDying;

extern const uint32_t ModHandReason_Claim;
extern const uint32_t ModHandReason_Free;

CoreGlobalWorkspace *g_pdriverdp_core_ws = NULL;

static void config_callback(void) {
    // FIXME: cmhg callback
    XOS_ServiceCall(Service_PDumperStarting);
}

static const uint8_t setdriver_table[] = {
    15, 16, 17, 18, 19, 20, 21, 22, 23, 24,
    25, 26, 27, 28, 29, 30, 31, 32, 33, 48, 255
};

static const char title_string[] = "PDriverDP";

_kernel_oserror *configure_init(CoreGlobalWorkspace *core_ws) {
    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;

    dp_ws->printer_pdumper_pointer = 0;
    dp_ws->printer_stringblocksize = 0;
    dp_ws->pdumper_list = 0;
    dp_ws->pending_info_flag = 0;
    dp_ws->pending_pdumper_command[0] = 0;
    dp_ws->printer_pdumper_number = (uint32_t)-1;

    g_pdriverdp_core_ws = core_ws;
    (void)XOS_AddCallBack((void *)config_callback, Service_PDumperStarting);

    core_ws->globalInfo.pixelResX = 120;
    core_ws->globalInfo.pixelResY = 180;
    const int features = PDriverInfo::Plotting_TransformedSprites |
                         PDriverInfo::Plotting_TransformedFonts |
                         PDriverInfo::Plotting_DrawPageFlags |
                         PDriverInfo::Features_MiscOp |
                         PDriverInfo::Features_SetDevice;
    core_ws->globalInfo.features = PDriverInfo::Features(features);
    core_ws->globalInfo.name = NULL;
    core_ws->globalInfo.htoneResX = 120;
    core_ws->globalInfo.htoneResY = 180;
    core_ws->globalInfo.printer = NULL;

    core_ws->size_globalwidth = 594960;
    core_ws->size_globalheight = 841920;
    core_ws->size_globalleftX = 17280;
    core_ws->size_globalbottomY = 72000 / 2;
    core_ws->size_globalrightX = 577680;
    core_ws->size_globaltopY = 841920 - 36000;

    dp_ws->printer_dump_depth = 24;
    dp_ws->printer_interlace = 0;
    dp_ws->printer_x_interlace = 0;
    dp_ws->printer_passes_per_line = 255;

    return NULL;
}

void configure_finalise(CoreGlobalWorkspace *core_ws) {
    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;

    XOS_ServiceCall(Service_PDumperDying);

    if (dp_ws->printer_stringblocksize != 0) {
        void *block = (void *)(uintptr_t)dp_ws->printer_stringblockptr;
        (void)XOS_Module(ModHandReason_Free, block, 0, NULL);
        dp_ws->printer_stringblocksize = 0;
        dp_ws->printer_stringblockptr = 0;
    }

    PDumperRecord *pdumper = (PDumperRecord *)(uintptr_t)dp_ws->pdumper_list;
    while (pdumper) {
        PDumperRecord *next = pdumper->next;
        (void)XOS_Module(ModHandReason_Free, pdumper, 0, NULL);
        pdumper = next;
    }
    dp_ws->pdumper_list = 0;
    if (g_pdriverdp_core_ws == core_ws) {
        g_pdriverdp_core_ws = NULL;
    }
}

_kernel_oserror *configure_vetinfo(_kernel_swi_regs* regs)
{
#if !Libra1
    if (regs && ((uint32_t)regs->r[3] & 1u) != 0u) {
        return LookupError(g_pdriverdp_core_ws, &ErrorBlock_PrintNoColour, title_string);
    }
#else
    UNUSED(regs);
#endif

    return NULL;
}

_kernel_oserror *configure_makeerror(uint32_t mask,
                                    uint32_t value,
                                    uint32_t features,
                                    CoreGlobalWorkspace *core_ws) {
    (void)mask;
    uint32_t mismatch = value ^ features;

    mismatch &= ~0x6u;          /* ignore colour restrictions */
    mismatch &= ~0x700u;        /* ignore plot capability */

    if ((mismatch & ~0xE00u) == 0) {
        return NULL;
    }

    /* Skip bits that should not raise errors. */
    mismatch &= ~0x6u;
    mismatch &= ~0x700u;

    if (mismatch == 0) {
        return NULL;
    }

    int bit = 0;
    while (((mismatch >> bit) & 1u) == 0u && bit < 31) {
        bit++;
    }

    const _kernel_oserror *table[32] = {
        &ErrorBlock_PrintNoColour,   /* bit 0 */
        NULL,                        /* bit 1 */
        NULL,                        /* bit 2 */
        &ErrorBlock_PrintBadFeatures,/* bit 3 */
        &ErrorBlock_PrintBadFeatures,/* bit 4 */
        &ErrorBlock_PrintBadFeatures,/* bit 5 */
        &ErrorBlock_PrintBadFeatures,/* bit 6 */
        &ErrorBlock_PrintBadFeatures,/* bit 7 */
        NULL,                        /* bit 8 */
        NULL,                        /* bit 9 */
        NULL,                        /* bit 10 */
        &ErrorBlock_PrintBadFeatures,/* bit 11 */
        &ErrorBlock_PrintBadFeatures,/* bit 12 */
        &ErrorBlock_PrintBadFeatures,/* bit 13 */
        &ErrorBlock_PrintBadFeatures,/* bit 14 */
        &ErrorBlock_PrintBadFeatures,/* bit 15 */
        &ErrorBlock_PrintBadFeatures,/* bit 16 */
        &ErrorBlock_PrintBadFeatures,/* bit 17 */
        &ErrorBlock_PrintBadFeatures,/* bit 18 */
        &ErrorBlock_PrintBadFeatures,/* bit 19 */
        &ErrorBlock_PrintBadFeatures,/* bit 20 */
        &ErrorBlock_PrintBadFeatures,/* bit 21 */
        &ErrorBlock_PrintBadFeatures,/* bit 22 */
        &ErrorBlock_PrintBadFeatures,/* bit 23 */
        &ErrorBlock_PrintNoScreenDump,   /* bit 24 */
        &ErrorBlock_PrintBadTransform,   /* bit 25 */
        &ErrorBlock_PrintNoIncludedFiles,/* bit 26 */
        NULL,                            /* bit 27 */
        &ErrorBlock_PrintBadFeatures,    /* bit 28 */
        &ErrorBlock_PrintBadFeatures,    /* bit 29 */
        &ErrorBlock_PrintBadFeatures,    /* bit 30 */
        &ErrorBlock_PrintBadFeatures     /* bit 31 */
    };

    const _kernel_oserror *err_block = table[bit];
    if (!err_block) {
        return NULL;
    }
    return LookupError(core_ws, err_block, title_string);
}

_kernel_oserror *configure_setprinter(CoreGlobalWorkspace *core_ws) {
    return LookupSingle(core_ws, &ErrorBlock_PrintBadSetPrinter);
}

_kernel_oserror *configure_setdriver(const CoreSetDriverArgs *args,
                                    CoreGlobalWorkspace *core_ws) {
    if (!args || !core_ws) {
        return NULL;
    }

    PDriverDPGlobalWorkspace *dp_ws = (PDriverDPGlobalWorkspace *)core_ws;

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
                void *block = (void *)(uintptr_t)dp_ws->printer_stringblockptr;
                (void)XOS_Module(ModHandReason_Free, block, 0, NULL);
            }
            void *block = NULL;
            _kernel_oserror *err = XOS_Module(ModHandReason_Claim, NULL,
                                             total_len, &block);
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
    PDumperRecord *pdumper = (PDumperRecord *)(uintptr_t)dp_ws->pdumper_list;
    while (pdumper) {
        if (pdumper->number == pdumper_number) {
            break;
        }
        pdumper = pdumper->next;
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

        _kernel_oserror *err = CallPDumper(core_ws, PDumperReason_SetDriver, &call);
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
            return LookupSingle(core_ws, &ErrorBlock_PrintOverflow);
        }
    } else {
        dp_ws->pending_pdumper_command[0] = 0;
    }

    if (pdumper_data) {
        memcpy(dp_ws->pending_info_data, pdumper_data, sizeof(dp_ws->pending_info_data));
    }

    return NULL;
}

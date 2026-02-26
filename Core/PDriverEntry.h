#ifndef CORE_SWIS_H
#define CORE_SWIS_H

#include "kernel.h"

// Maps to SWIs.s, but that would clash with swis.h.

/* SWI entry points (cmhg-style). */
_kernel_oserror *PDriver_Info_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_SetInfo_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_CheckFeatures_Handler(int number,
                                               _kernel_swi_regs *r,
                                               void *pw);
_kernel_oserror *PDriver_PageSize_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_SetPageSize_Handler(int number,
                                             _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_CreateJob_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_FontSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_EndJob_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_AbortJob_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_Reset_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_GiveRectangle_Handler(int number,
                                               _kernel_swi_regs *r,
                                               void *pw);
_kernel_oserror *PDriver_DrawPage_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_GetRectangle_Handler(int number,
                                              _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_CancelJob_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_CancelJob_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_CreateJob_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_DeclareFont_Handler(int number,
                                             _kernel_swi_regs *r,
                                             void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_MiscOp_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_MiscOp_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_BadSWI_Handler(int number, _kernel_swi_regs *r, void *pw);
_kernel_oserror *PDriver_JPEGSWI_Handler(int number, _kernel_swi_regs *r, void *pw);

#endif

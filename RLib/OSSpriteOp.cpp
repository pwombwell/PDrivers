#include "RLib.h"
#include "OSSpriteOp.h"

Error *OSSpriteOp::xreadSpriteInfo(Flags flags, Area const* area, Id id,
                                    int& width, int& height, bool& mask,
                                    OS::Mode& mode)
{
    uint32_t r3 = 0, r4 = 0, r5 = 0, r6 = 0;
    const void *id_ptr = ((flags & Flags_Ptr) != 0) ?
        (const void *)id.toHeader() : (const void *)id.toName();
    _kernel_oserror *err = _swix(OS_SpriteOp,
                                 _INR(0,2) | _OUTR(3,6),
                                 (uint32_t)flags | SpriteReason_ReadSpriteSize,
                                 uint32_t(area),
                                 uint32_t(id_ptr),
                                 &r3, &r4, &r5, &r6);
    if (err != nullptr)
        return err;

    width = (int)r3;
    height = (int)r4;
    mask = r5 != 0u;
    mode = OS::Mode(r6);
    return nullptr;
}

Error *OSSpriteOp::xselectSprite(Flags flags, Area const* area, Id id, Header*& header)
{
    uint32_t r2 = 0;
    const void *id_ptr = ((flags & Flags_Ptr) != 0) ?
        (const void *)id.toHeader() : (const void *)id.toName();
    _kernel_oserror *err = _swix(OS_SpriteOp,
                                 _INR(0,2) | _OUT(2),
                                 (uint32_t)flags | SpriteReason_SelectSprite,
                                 uint32_t(area),
                                 uint32_t(id_ptr),
                                 &r2);
    if (err != nullptr)
        return err;

    header = (Header *)(uintptr_t)r2;
    return nullptr;
}

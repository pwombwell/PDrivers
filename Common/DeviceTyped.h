#ifndef COMMON_DEVICETYPED_H
#define COMMON_DEVICETYPED_H

#include "Core/Device.h"

#include "DeviceTypes.h"

/*
 * Non-breaking typed overloads for Core/Device.h entry points.
 *
 * Raw integer/pointer forms remain the backend contract. These wrappers only
 * encode units/packing and transformed-plot flags while call sites migrate.
 */

inline _kernel_oserror* pagebox_setnewbox(const OS::Rect& rect, CoreWS& ws)
{
    return pagebox_setnewbox(rect.left.raw(),
                             rect.bottom.raw(),
                             rect.right.raw(),
                             rect.top.raw(),
                             ws);
}

inline _kernel_oserror* colour_setrealrgb(DeviceRgb colour, CoreWS& ws)
{
    return colour_setrealrgb(colour.bbggrr00(), ws);
}

inline uint8_t colour_rgbtopixval(DeviceRgb colour, CoreWS& ws)
{
    return colour_rgbtopixval(colour.bbggrr00(), ws);
}

inline DevicePixelValue colour_rgbtopixvalwide(DeviceRgb colour, CoreWS& ws)
{
    DevicePixelValue pixel;
    colour_rgbtopixvalwide(colour.bbggrr00(),
                           &pixel.value,
                           &pixel.bytes,
                           ws);
    return pixel;
}

inline _kernel_oserror* font_bg(DeviceGCOL gcol, CoreWS& ws)
{
    return font_bg(gcol.raw(), ws);
}

inline _kernel_oserror* font_fg(DeviceGCOL gcol, CoreWS& ws)
{
    return font_fg(gcol.raw(), ws);
}

inline _kernel_oserror* font_absbg(DeviceRgb colour, CoreWS& ws)
{
    return font_absbg(colour.bbggrr00(), ws);
}

inline _kernel_oserror* font_absfg(DeviceRgb colour, CoreWS& ws)
{
    return font_absfg(colour.bbggrr00(), ws);
}

inline _kernel_oserror* sprite_put(uint32_t reason,
                                   const Sprite::Selector& sprite,
                                   const OS::Point& point,
                                   uint32_t gcolAction,
                                   const DeviceScale* scale,
                                   const ColourTrans::Block* table,
                                   int32_t handle,
                                   CoreWS& ws)
{
    return sprite_put(reason,
                      sprite,
                      point.x.raw(),
                      point.y.raw(),
                      gcolAction,
                      device_scale_raw(scale),
                      table,
                      handle,
                      ws);
}

inline _kernel_oserror* sprite_mask(uint32_t reason,
                                    const Sprite::Selector& sprite,
                                    const OS::Point& point,
                                    uint32_t gcolAction,
                                    const DeviceScale* scale,
                                    const ColourTrans::Block* table,
                                    int32_t handle,
                                    CoreWS& ws)
{
    return sprite_mask(reason,
                       sprite,
                       point.x.raw(),
                       point.y.raw(),
                       gcolAction,
                       device_scale_raw(scale),
                       table,
                       handle,
                       ws);
}

inline _kernel_oserror* sprite_plotmasktransformed(uint32_t reason,
                                                   const Sprite::Selector& sprite,
                                                   const DeviceSourceRect* sourceRect,
                                                   uint32_t gcolAction,
                                                   const Draw::Matrix* matrix,
                                                   const ColourTrans::Block* table,
                                                   CoreWS& ws)
{
    uint32_t flags = sourceRect ? (1u << 1) : 0u;
    return sprite_plotmasktransformed(reason,
                                      sprite,
                                      flags,
                                      device_source_rect_raw(sourceRect),
                                      gcolAction,
                                      device_draw_matrix_raw(matrix),
                                      table,
                                      ws);
}

inline _kernel_oserror* sprite_plotmasktransformed(uint32_t reason,
                                                   const Sprite::Selector& sprite,
                                                   const DeviceSourceRect* sourceRect,
                                                   uint32_t gcolAction,
                                                   const DeviceDestCoords& destCoords,
                                                   const ColourTrans::Block* table,
                                                   CoreWS& ws)
{
    uint32_t flags = (1u << 0) | (sourceRect ? (1u << 1) : 0u);
    return sprite_plotmasktransformed(reason,
                                      sprite,
                                      flags,
                                      device_source_rect_raw(sourceRect),
                                      gcolAction,
                                      device_dest_coords_raw(&destCoords),
                                      table,
                                      ws);
}

inline _kernel_oserror* sprite_plotspritetransformed(uint32_t reason,
                                                     const Sprite::Selector& sprite,
                                                     const DeviceSourceRect* sourceRect,
                                                     uint32_t gcolAction,
                                                     const Draw::Matrix* matrix,
                                                     const ColourTrans::Block* table,
                                                     CoreWS& ws)
{
    uint32_t flags = sourceRect ? (1u << 1) : 0u;
    return sprite_plotspritetransformed(reason,
                                        sprite,
                                        flags,
                                        device_source_rect_raw(sourceRect),
                                        gcolAction,
                                        device_draw_matrix_raw(matrix),
                                        table,
                                        ws);
}

inline _kernel_oserror* sprite_plotspritetransformed(uint32_t reason,
                                                     const Sprite::Selector& sprite,
                                                     const DeviceSourceRect* sourceRect,
                                                     uint32_t gcolAction,
                                                     const DeviceDestCoords& destCoords,
                                                     const ColourTrans::Block* table,
                                                     CoreWS& ws)
{
    uint32_t flags = (1u << 0) | (sourceRect ? (1u << 1) : 0u);
    return sprite_plotspritetransformed(reason,
                                        sprite,
                                        flags,
                                        device_source_rect_raw(sourceRect),
                                        gcolAction,
                                        device_dest_coords_raw(&destCoords),
                                        table,
                                        ws);
}

inline _kernel_oserror* vdu5_char(uint8_t ch, const OS::Point& point, CoreWS& ws)
{
    return vdu5_char(ch, point.x.raw(), point.y.raw(), ws);
}

inline _kernel_oserror* vdu5_delete(const OS::Point& point, CoreWS& ws)
{
    return vdu5_delete(point.x.raw(), point.y.raw(), ws);
}

inline _kernel_oserror* jpeg_plotscaled(const uint8_t* jpeg,
                                        const OS::Point& point,
                                        const DeviceScale* scale,
                                        uint32_t length,
                                        uint32_t flags,
                                        CoreWS& ws)
{
    return jpeg_plotscaled(jpeg,
                           point.x.raw(),
                           point.y.raw(),
                           device_scale_raw(scale),
                           length,
                           flags,
                           ws);
}

inline _kernel_oserror* jpeg_plottransformed(const uint8_t* jpeg,
                                             const Draw::Matrix* matrix,
                                             uint32_t length,
                                             CoreWS& ws)
{
    return jpeg_plottransformed(jpeg,
                                0,
                                device_draw_matrix_raw(matrix),
                                length,
                                ws);
}

inline _kernel_oserror* jpeg_plottransformed(const uint8_t* jpeg,
                                             const DeviceDestCoords& destCoords,
                                             uint32_t length,
                                             CoreWS& ws)
{
    return jpeg_plottransformed(jpeg,
                                1u << 0,
                                device_dest_coords_raw(&destCoords),
                                length,
                                ws);
}

inline _kernel_oserror* picture_insert(const uint8_t* path,
                                       const OS::Point& bottomLeft,
                                       const OS::Point& bottomRight,
                                       const OS::Point& topLeft,
                                       CoreWS& ws)
{
    return picture_insert(path,
                          bottomLeft.x.raw(),
                          bottomLeft.y.raw(),
                          bottomRight.x.raw(),
                          bottomRight.y.raw(),
                          topLeft.x.raw(),
                          topLeft.y.raw(),
                          ws);
}

#endif

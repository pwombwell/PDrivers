#ifndef COMMON_DEVICETYPED_H
#define COMMON_DEVICETYPED_H

#include "Core/PDriver.h"
#include "Core/Device.h"

#include "DeviceTypes.h"

/*
 * Non-breaking typed overloads for Core/Device.h entry points.
 *
 * Raw integer/pointer forms remain the backend contract. These wrappers only
 * encode units/packing and transformed-plot flags while call sites migrate.
 */


inline MyError colour_setrealrgb(DeviceRgb colour, CoreWS& ws)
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

inline MyError font_bg(DeviceGCOL gcol, CoreWS& ws)
{
    return font_bg(gcol.raw(), ws);
}

inline MyError font_fg(DeviceGCOL gcol, CoreWS& ws)
{
    return font_fg(gcol.raw(), ws);
}

inline MyError font_absbg(DeviceRgb colour, CoreWS& ws)
{
    return font_absbg(colour.bbggrr00(), ws);
}

inline MyError font_absfg(DeviceRgb colour, CoreWS& ws)
{
    return font_absfg(colour.bbggrr00(), ws);
}

inline MyError vdu5_char(uint8_t ch, const Point<OS::Unit>& point, CoreWS& ws)
{
    return vdu5_char(ch, point.x.raw(), point.y.raw(), ws);
}

inline MyError vdu5_delete(const Point<OS::Unit>& point, CoreWS& ws)
{
    return vdu5_delete(point.x.raw(), point.y.raw(), ws);
}

inline MyError picture_insert(const uint8_t* path,
                                       const Point<OS::Unit>& bottomLeft,
                                       const Point<OS::Unit>& bottomRight,
                                       const Point<OS::Unit>& topLeft,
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

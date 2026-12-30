#include "Core/PDriver.h"
#include "Destination.h"

#include "Core/UserRectangle.h"
#include "PDriverPDF/Output.h"

namespace PDF {

static int32_t transformCoord(int64_t x, int64_t y, int32_t a, int32_t c,
                              OS::Millipoint position)
{
    // Apply the 16.16 matrix in OS units before converting to millipoints.
    const int64_t ax = a * x;
    const int64_t cy = c * y;
    const int64_t whole = ax / 65536 + cy / 65536;
    const int64_t fraction = ax % 65536 + cy % 65536;
    const int64_t coord = position.raw() + whole * 400 + fraction * 400 / 65536;
    const int32_t maximum = Base::numericMax(static_cast<int32_t*>(nullptr));
    const int32_t minimum = Base::numericLowest(static_cast<int32_t*>(nullptr));
    if (coord > maximum)
        return maximum;
    if (coord < minimum)
        return minimum;
    return static_cast<int32_t>(coord);
}

Rect<Point> transformBox(const Rect<OS::Unit>& source, const UserRectangle& rectangle)
{
    const Geometry::LinearTransform& matrix = rectangle.recttransform;
    const int64_t xs[] = {
        int64_t(source.x0.raw()) - rectangle.rectoffset.dx.raw(),
        int64_t(source.x1.raw()) - rectangle.rectoffset.dx.raw()
    };
    const int64_t ys[] = {
        int64_t(source.y0.raw()) - rectangle.rectoffset.dy.raw(),
        int64_t(source.y1.raw()) - rectangle.rectoffset.dy.raw()
    };
    const Point maximum = Base::numericMax(static_cast<Point*>(nullptr));
    const Point minimum = Base::numericLowest(static_cast<Point*>(nullptr));
    Rect<Point> box(maximum, maximum, minimum, minimum);
    for (unsigned i = 0; i < 2; ++i) {
        for (unsigned j = 0; j < 2; ++j) {
            const Point x = transformCoord(xs[i], ys[j], matrix.a.raw(), matrix.c.raw(),
                                           rectangle.rectbottomleft.x);
            const Point y = transformCoord(xs[i], ys[j], matrix.b.raw(), matrix.d.raw(),
                                           rectangle.rectbottomleft.y);
            if (x < box.x0)
                box.x0 = x;
            if (x > box.x1)
                box.x1 = x;
            if (y < box.y0)
                box.y0 = y;
            if (y > box.y1)
                box.y1 = y;
        }
    }
    return box;
}

MyError writeBoxCoordinates(Output& output, const Rect<Point>& box)
{
    MyError err;
    if ((err = output.writeCoordSpace(box.x0)) != nullptr)
        return err;
    if ((err = output.writeCoordSpace(box.y0)) != nullptr)
        return err;
    if ((err = output.writeCoordSpace(box.x1)) != nullptr)
        return err;
    return output.writeCoord(box.y1);
}

MyError Destination::write(Output& output) const
{
    MyError err;
    if ((err = output.str('[')) != nullptr)
        return err;
    if ((err = output.num(m_page.value())) != nullptr)
        return err;
    if (m_box.isEmpty()) {
        if ((err = output.str(" 0 R /Fit")) != nullptr)
            return err;
    } else {
        if ((err = output.str(" 0 R /FitR ")) != nullptr)
            return err;
        if ((err = writeBoxCoordinates(output, m_box)) != nullptr)
            return err;
    }
    return output.str(']');
}

} // namespace PDF

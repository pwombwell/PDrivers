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
    const int64_t sourceLeft = int64_t(source.x0.raw()) - rectangle.rectoffset.dx.raw();
    const int64_t sourceRight = int64_t(source.x1.raw()) - rectangle.rectoffset.dx.raw();
    const int64_t sourceBottom = int64_t(source.y0.raw()) - rectangle.rectoffset.dy.raw();
    const int64_t sourceTop = int64_t(source.y1.raw()) - rectangle.rectoffset.dy.raw();

    int32_t left = transformCoord(sourceLeft, sourceBottom, matrix.a.raw(), matrix.c.raw(),
                                   rectangle.rectbottomleft.x);
    int32_t bottom = transformCoord(sourceLeft, sourceBottom, matrix.b.raw(), matrix.d.raw(),
                                     rectangle.rectbottomleft.y);
    int32_t right = left;
    int32_t top = bottom;
    for (unsigned corner = 1; corner < 4; ++corner) {
        const int64_t xSource = (corner & 2) ? sourceRight : sourceLeft;
        const int64_t ySource = (corner & 1) ? sourceTop : sourceBottom;
        const int32_t x = transformCoord(xSource, ySource, matrix.a.raw(), matrix.c.raw(),
                                         rectangle.rectbottomleft.x);
        const int32_t y = transformCoord(xSource, ySource, matrix.b.raw(), matrix.d.raw(),
                                         rectangle.rectbottomleft.y);
        if (x < left)
            left = x;
        if (x > right)
            right = x;
        if (y < bottom)
            bottom = y;
        if (y > top)
            top = y;
    }
    Rect<Point> box;
    box.x0 = Point(left);
    box.y0 = Point(bottom);
    box.x1 = Point(right);
    box.y1 = Point(top);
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

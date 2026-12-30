#ifndef PDRIVERPDF_PDF_DESTINATION_H
#define PDRIVERPDF_PDF_DESTINATION_H

#include "ObjectId.h"

#include "PDriverPDF/Types.h"

#include "RLib/Geometry.h"

class Output;
class UserRectangle;

namespace PDF {

struct Destination {
    MyError write(Output& output) const;

    PageObjectId m_page;
    Rect<Point>  m_box;
};

Rect<Point> transformBox(const Rect<OS::Unit>& box, const UserRectangle& rectangle);
MyError writeBoxCoordinates(Output& output, const Rect<Point>& box);

} // namespace PDF

#endif

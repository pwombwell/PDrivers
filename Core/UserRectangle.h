#ifndef CORE_USERRECTANGLE_H
#define CORE_USERRECTANGLE_H

#include "PDriver.h"
#include "RLibX/Utils/List.h"

/* User-specified rectangle definition (R9-relative in assembler). */
class UserRectangle {
//    template <typename T>
//    friend class riscos::Utils::List;

public:
    UserRectangle* next() const { return m_next; }

    uint32_t rectangleid;
    uint32_t rectanglebg;

    Point<OS::Unit> rectoffset;
    Point<OS::Unit> rectbox; // size
    Base::Fixed<16> recttransform[4];
    Point<OS::Millipoint> rectbottomleft;

public: // FIXME: Norcroft bug - can't friend namespaces
    UserRectangle* m_next;
};

typedef riscos::Utils::List<UserRectangle> UserRectangleList;

#endif

#ifndef CORE_USERRECTANGLE_H
#define CORE_USERRECTANGLE_H

#include "RLibX/Utils/List.h"

/* User-specified rectangle definition (R9-relative in assembler). */
class UserRectangle {
//    template <typename T>
//    friend class riscos::Utils::List;

public:
    UserRectangle* next() const { return m_next; }

    uint32_t rectangleid;
    uint32_t rectanglebg;

    int32_t rectoffset[2];
    int32_t rectbox[2];
    int32_t recttransform[4];
    int32_t rectbottomleft[2];

public: // FIXME: Norcroft bug - can't friend namespaces
    UserRectangle* m_next;
};

typedef riscos::Utils::List<UserRectangle> UserRectangleList;

#endif

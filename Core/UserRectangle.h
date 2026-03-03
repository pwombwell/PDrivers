#ifndef CORE_USERRECTANGLE_H
#define CORE_USERRECTANGLE_H

#include "RLib/List.h"

/* User-specified rectangle definition (R9-relative in assembler). */
class UserRectangle {
    template <typename T>
    friend class List;

public:
    UserRectangle* next() const { return m_next; }

    uint32_t rectangleid;
    uint32_t rectanglebg;

    int32_t rectoffset[2];
    int32_t rectbox[2];
    int32_t recttransform[4];
    int32_t rectbottomleft[2];

private:
    UserRectangle* m_next;
};

typedef List<UserRectangle> UserRectangleList;

#endif

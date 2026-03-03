#pragma once

/* User-specified rectangle definition (R9-relative in assembler). */
class UserRectangle {
    struct UserRectangle *nextrectangle;
    uint32_t rectangleid;
    uint32_t rectanglebg;

    int32_t rectoffset[2];
    int32_t rectbox[2];
    int32_t recttransform[4];
    int32_t rectbottomleft[2];
};

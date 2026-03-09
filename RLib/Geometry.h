#pragma once

#include "RLib.h"


// A Size container, using unsigned values.
struct Size {
    Size() { (void)this; }
    Size(uint32_t width, uint32_t height) : width(width), height(height) { }
    Size(const Size& size) : width(size.width), height(size.height) { }

    uint32_t width, height;
};

struct IntRect {
    int32_t x0, y0, x1, y1;

    int32_t width() const { return x1 - x0; }
    int32_t height() const { return y1 - y0; }

    // Clip this rectangle to rect.
    // Convention: x0/y0 are inclusive, x1/y1 are exclusive.
    void clipWith(const IntRect& rect) {
        // Intersection under the inclusive/exclusive convention.
        if (x0 < rect.x0) x0 = rect.x0;
        if (y0 < rect.y0) y0 = rect.y0;
        if (x1 > rect.x1) x1 = rect.x1;
        if (y1 > rect.y1) y1 = rect.y1;
    }

    void empty() { x0 = y0 = 0x7fffffff; x1 = y1 = (int32_t)0x80000000u; }
    bool isEmpty() const { return x1 <= x0 || y1 <= y0; }
};

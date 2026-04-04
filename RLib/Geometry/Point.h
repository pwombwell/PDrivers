#ifndef RLIB_GEOMETRY_POINT_H
#define RLIB_GEOMETRY_POINT_H
#pragma once

#include "RLib/RLib.h"

namespace riscos {
namespace Geometry {

template<typename T> struct Offset;

template<typename T>
struct Point {
    T x;
    T y;

    Point() {}
    Point(const Point& rhs) : x(rhs.x), y(rhs.y) {}
    Point(const T& x, const T& y) : x(x), y(y) {}

    // Defined in GeometryOperators.h. Include Geometry.h.
    template<typename U> Point& operator+=(const Offset<U>& rhs);
    template<typename U> Point& operator-=(const Offset<U>& rhs);

    // Depreceted - assuming Norcroft can handle += Offset<T>!
    //Point& operator+=(const Point& rhs) { x += rhs.x; y += rhs.y; return *this; }
    //Point& operator-=(const Point& rhs) { x -= rhs.x; y -= rhs.y; return *this; }

    Point operator+(const Point& rhs) const { return Point(x + rhs.x, y + rhs.y); }
    Point operator-(const Point& rhs) const { return Point(x - rhs.x, y - rhs.y); }
    Point operator-() const { return Point(-x, -y); }

    bool operator==(const Point& rhs) const { return x == rhs.x && y == rhs.y; }
};

} } // namsepace riscos::Geometry

#endif

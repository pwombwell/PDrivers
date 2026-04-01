

#pragma once

#include "Point.h"
#include "Offset.h"

namespace riscos {
namespace Geometry {

template<typename T>
template<typename U>
inline Point<T>& Point<T>::operator+=(const Offset<U>& rhs)
{
    x += rhs.dx;
    y += rhs.dy;
    return *this;
}

template<typename T>
template<typename U>
inline Point<T>& Point<T>::operator-=(const Offset<U>& rhs)
{
    x -= rhs.dx;
    y -= rhs.dy;
    return *this;
}

template<typename T>
inline Point<T> operator+(const Point<T>& point, const Offset<T>& offset)
{
    return Point<T>(point.x + offset.dx, point.y + offset.dy);
}

template<typename T>
inline Point<T> operator+(const Offset<T>& offset, const Point<T>& point)
{
    return Point<T>(point.x + offset.dx, point.y + offset.dy);
}

template<typename T>
inline Point<T> operator-(const Point<T>& point, const Offset<T>& offset)
{
    return Point<T>(point.x - offset.dx, point.y - offset.dy);
}

template<typename T>
inline Offset<T> operator-(const Point<T>& lhs, const Point<T>& rhs)
{
    return Offset<T>(lhs.x - rhs.x, lhs.y - rhs.y);
}

} } // namespace riscos::Geometry
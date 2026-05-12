#include "Draw.h"

namespace riscos {
namespace Draw {

Matrix&
Matrix::operator *= (const Matrix& x)
{
    Draw::TransformUnit t_a(a);
    Draw::TransformUnit t_b(b);
    Draw::TransformUnit t_c(c);
    Draw::TransformUnit t_d(d);

    a =  t_a*x.a + t_c*x.b;
    b =  t_b*x.a + t_d*x.b;
    c =  t_a*x.c + t_c*x.d;
    d =  t_b*x.c + t_d*x.d;
#ifdef FLOAT_TRANSFORM
    m_e += t_a*x.m_e + t_c*x.m_f;
    m_f += t_b*x.m_e + t_d*x.m_f;
#else
    int64_t t_e = (int64_t(t_a.raw()) * x.e.raw() +
                   int64_t(t_c.raw()) * x.f.raw()) >> 16;

    int64_t t_f = (int64_t(t_b.raw()) * x.e.raw() +
                   int64_t(t_d.raw()) * x.f.raw()) >> 16;

    e += Draw::Unit::fromRaw(int32_t(t_e));
    f += Draw::Unit::fromRaw(int32_t(t_f));
#endif
    return *this;
}

} // namespace Draw
} // namespace riscos

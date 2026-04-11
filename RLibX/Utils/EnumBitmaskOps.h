#ifndef RLIBX_UTILS_ENUMBITMASKOPS_H
#define RLIBX_UTILS_ENUMBITMASKOPS_H

#define DEFINE_ENUM_BITWISE_OPERATORS(EnumType)                           \
    inline EnumType operator|(EnumType a, EnumType b)                     \
    { return EnumType(unsigned(a) | unsigned(b)); }                       \
                                                                          \
    inline EnumType operator&(EnumType a, EnumType b)                     \
    { return EnumType(unsigned(a) & unsigned(b)); }                       \
                                                                          \
    inline EnumType operator^(EnumType a, EnumType b)                     \
    { return EnumType(unsigned(a) ^ unsigned(b)); }                       \
                                                                          \
    inline EnumType operator~(EnumType a)                                 \
    { return EnumType(~unsigned(a)); }                                    \
                                                                          \
    inline EnumType& operator|=(EnumType& a, EnumType b)                  \
    { a = a | b; return a; }                                              \
                                                                          \
    inline EnumType& operator&=(EnumType& a, EnumType b)                  \
    { a = a & b; return a; }                                              \
                                                                          \
    inline EnumType& operator^=(EnumType& a, EnumType b)                  \
    { a = a ^ b; return a; }                                              \
    typedef int EnumType##_enum_bitwise_operators_typedef

#endif

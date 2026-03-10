#ifndef RLIB_FONTSTRING_H
#define RLIB_FONTSTRING_H

#include "RLib.h"

class FontString
{
public:
    FontString(const char* text) : m_text(text) {}

    const char* text() const { return m_text; }

    const char* findField(char letter) const;
    const char* locateName() const;

    bool fieldEqualsAscii(char letter, const char* text) const;
    int compareByNameEncodingMatrix(const FontString& other) const;

    static int compareSegmentCaseless(const char* lhs, const char* rhs);

private:
    static uint8_t lowercaseAscii(char c);

    const char* m_text;
};

int font_locateescape(const char** textInOut, char letter);
int font_locatename(const char** nameInOut);
int font_compareR4andR5(const char* lhs, const char* rhs);
int font_comparenames(const char* a, const char* b);

#endif

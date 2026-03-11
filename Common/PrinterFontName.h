#ifndef COMMON_PRINTERFONTNAME_H
#define COMMON_PRINTERFONTNAME_H

#include "Core/PDriver.h"

struct _kernel_oserror;
struct FontBlockEnumerationRecord;

class PrinterFontMapping
{
public:
    PrinterFontMapping();

    const char* lookup(FontHandle handle) const { return m_names[handle]; }
    void remember(FontHandle handle, const char* printerFontName) { m_names[handle] = printerFontName; }
    void forget(FontHandle handle) { m_names[handle] = nullptr; }
    void clear();

private:
    const char* m_names[256];
};

class PrinterFontResolution
{
public:
    enum Source {
        Source_Cache,
        Source_Verbose,
        Source_Declared
    };

    PrinterFontResolution()
        : m_name(nullptr),
          m_source(Source_Declared)
    {
    }

    const char* name() const { return m_name; }
    bool fromCache() const { return m_source == Source_Cache; }
    bool wasDeclared() const { return m_source == Source_Declared; }

private:
    friend class PrinterFontName;

    const char* m_name;
    Source      m_source;
};

class PrinterFontName
{
public:
    static const char* defaultName();
    static const char* nullName();

    static const char* locateOrDefault(const char* fontDefinition);
    static const char* locateVerboseOrDefault(char* fontDefinition);
    static const char* resolveDeclaredOrDefault(const char* fontDefinition,
                                                uint32_t desiredFlags,
                                                FontBlockEnumerationRecord& enumRecord);
    static PrinterFontResolution resolveForHandle(FontHandle handle,
                                                  char* fontDefinition,
                                                  bool verbose,
                                                  PrinterFontMapping& mapping,
                                                  FontBlockEnumerationRecord& enumRecord,
                                                  uint32_t resourceFlags,
                                                  uint32_t declaredFlags);
    static _kernel_oserror* noteDeclared(const char* alienName,
                                         uint32_t flags);

    static bool equalsIgnoreCase(const char* lhs, const char* rhs);
    static bool containsIgnoreCase(const char* text, const char* needle);
    static bool startsIgnoreCase(const char* text, const char* prefix);
    static bool isPdfSymbolic(const char* name);
    static const char* trimName(const char* name, char* buffer, size_t size);
    static const char* mapToPdfBase14(const char* name, bool* symbolicOut);

private:
    static uint8_t lowercaseAscii(char c);
};

#endif

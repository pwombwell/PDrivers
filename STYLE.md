# C++ Style Guide

If style rules conflict elsewhere, this file is the source of truth.

## Naming
- Member variables MUST use `m_` prefix with lowerCamelCase after.
- Locals/parameters use lowerCamelCase.
- Types/classes use UpperCamelCase.
- Keep existing external/API names unchanged, though renames can be suggested.
- Camel case where the word is an acronym are more controversial and should either match similar examples, or as me. eg. PdfDocument vs PDFDocument. I probably think of something like PDF::Document, to avoid the problem, though we don't yet have namespace support in Norcroft.

Examples:
- Member: `m_head`, `m_fontList`, `m_next`
- Local: `newBlock`, `fontFlags`, `rectCount`
- Type: `FontBlockList`, `UserRectangleList`

Do NOT use:
- Member lowerCamelCase like `mHead`
- Local snake_case like `new_block` (unless matching legacy code nearby)

## Include Order (strict)
- 1)  `#include "PDriver.h"` (if .cpp)
- 2) This file’s own header (if .cpp)
- 3) Other headers from this directory (no prefix), alphabetically
- 4) Project headers, alphabetically (`Core`, `Utils`, `PDriverV`, ...)
- 5) RLib headers, alphabetically
- 6) System/C headers (`<...>`), alphabetically
- Use one blank line between groups.

This means project headers go before C/C++ system headers.

## Includes
- Header files should only include what they require; forward declarations are preferred where practical. They should assume stdint/stddef.h are already included as all (non-RLib) files includes PDriver.h and all RLib files include RLib.h.
- `.cpp` files should follow the include order above so dependency gaps surface early.

## Declaration Formatting (strict)
- `*` and `&` bind to the type, never the variable name.
- This applies everywhere: return types, parameters, locals, members, typedefs, and function pointers.
- Always write `Type* value`, `Type& value`, `const Type* value`.
- Never write `Type *value`, `Type &value`, `const Type *value`.

Examples:
- `Header* header();`
- `Type* ptr;`
- `const char* text;`
- `_kernel_oserror* err;`
- `void setNode(Node* node);`

Do NOT use:
- `Header *header();`
- `Type *ptr;`
- `const char *text;`
- `_kernel_oserror *err;`

## Braces
- Function opening brace on next line in the .cpp file.
- Inline functions can have the opening brace on the same line, only if it's in the class declaration in the .h.
- Class opening brace on the next line, unless it's simple with no inheritance.
- `if/while/for` opening brace on same line (if not too complex)
- Omit braces for single-line `if/while/for` bodies unless needed for clarity.

## Defensive Style
- Prefer direct code over defensive guards unless required for correctness.
- Don’t add self-copy checks etc. unless explicitly requested.

## Null, Comments, Whitespace
- Prefer `nullptr` in C++.
- Use as many comments from the original `.s` files as applicable.
- Vertical whitespace is appreciated.

## Immediate numbers
- Unsigned immediates don't usually need a 'u' suffix, only if they're bitfields or likely to lead to signed overflow.

Examples:
- `uint32_t potato = 4;`
- `uint32_t bigPotato = 0xffffffffu;`
- `uint32_t potatoFlag = 1u<<15;`

## Member alignment and whitespace
- Members variables should be aligned as much as possible, at least within their groupings. It's acceptable to have unusually long names unaligned, to avoid all others being indented stupidly.

Example:
- ```
    uint32_t m_member;
    bool     m_bool;

    PDFDocument::FontRecord* m_fontRecord;```

## C++ new/delete
- Norcroft is a pre-C++98 compiler. There are no exceptions (or namespaces). However, we can use new/delete for simple objects. Callers to ne() must check for failure (nullptr) and return a suitable _kernel_oserror* to their caller. This means constructors must not allocate memory.
- Prefer constructors to initialise members, and if that succeeds, a call to a `bool init()` method that does anything more complex (like allocate memory that that object may require). However, sometimes it's cleaner to do a simple allocation in the constructor, and use `init()` to check.

Examples:
- ```
    PDFImageRecord* rec = new PDFImageRecord(...);
    if (!rec || !rec->init()) {
        delete rec;
        return heapfailureblock;
    }```

## Char vs uint8_t
- Text should generally be considered char. For range comparisons that may cross zero, cast to uint8_t, eg. `if (uint8_t(c) < 32)`, not for the pointer to be cast to uint8. There's no need for a cast if it's checking a range like `if (c >= 'a' && c <= 'z')`.
- Prefer 'c' rather than 'ch'.

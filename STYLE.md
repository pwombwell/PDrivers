# C++ Style Guide

If style rules conflict elsewhere, this file is the source of truth.

## Naming
- Member variables MUST use `m_` prefix with snake_case.
- Locals/parameters use lowerCamelCase.
- Types/classes use UpperCamelCase.
- Keep existing external/API names unchanged, though renames can be suggested.

Examples:
- Member: `m_head`, `m_font_list`, `m_next`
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
- Pointer star and reference ampersand stick to the type, not the name.
- Write `_kernel_oserror* empty();` not `_kernel_oserror *empty();`
- Write `Type* ptr;` not `Type *ptr;`
- Write `const char* s;` not `const char *s;`

Examples:
- `_kernel_oserror* DeclaredFontList::empty()`
- `FontBlock* head() const`
- `const UserRectangle* rect`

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

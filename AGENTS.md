Compiler is in /Users/piers/Develop/GitHub/Norcroft/Norcroft/bin/n++-riscos
Headers should include RLib.h so they get nullptr, uint32_t, etc.

# Coding style for Codex

## Includes
 - Header files should include whatever they require that isn't standard (eg. something in RLib/Sprites.h if they need its definitions). Forward declarations preferred.
 - cpp files should start #include PDriver.h. That current includes Config.h and RLib.h (to get nullptr). Then their applicable header, then any other headers in order:
   - #include PDriver.h
   - #include MyHeader.h (same filename as the .cpp file)
   - blank line
   - #include any headers from this directory (without the prefix)
   - blank line
   - #include any headers from other PDriver directories - ie. Core, Utils, PDriverV (maybe renamed to Utils)...
   - blank line
   - #include any headers from RLib.
   - blank line
   - #include any standard C headers
 - that strict ordering ensures everything is forced to include what they depend on.

## Pointers and references
 - *s and &s for variables. Should cling to the type, not the variable name (WebKit style):
   eg. "_kernel_oserror* blah()".
 - 

## Braces
- Function/class opening brace on next line:
  - `_kernel_oserror *Foo::bar()`
  - `{`
- `if/while/for` opening brace on same line.
- Omit braces for single-line `if/while/for` bodies unless needed for clarity.

## Naming
- No underscores in local/member variable names.
- Use lowerCamelCase for locals/functions.
- Use UpperCamelCase for classes/types.
- Use m_lowerCamelCase for members.
- Avoid snake_case unless matching existing external API/symbols.

## Defensive style
- Prefer direct code over defensive guards unless required for correctness.
- Don’t add “self-copy” checks etc. unless explicitly requested.

## Null/style
- Prefer `nullptr` in C++.
- Use as many comments from the original .s files as applicable.
- Vertical whitespace is appreciated.


// Do not include directly!
// Included by OS.h

struct ModeSelector;

// A Mode is also called a ModeSpecifier in RO3.5+.
// https://www.riscosopen.org/wiki/documentation/show/Mode%20Specifier
struct Mode {
  Mode() { (void)this; }
  Mode(uint32_t number) { u.number = number; }
  Mode(ModeSelector* selector) { u.selector = selector; }

  bool isNumber() const   { return u.number > 256; }
  bool isSelector() const { return !isNumber() && (u.number & 1) == 0; }
  bool isSpriteOpModeWord() const { return !isSelector(); }

  uint32_t toNumber() const { return u.number; }
  ModeSelector* toSelector() const { return u.selector; }

private:
  union {
    uint32_t number;
    ModeSelector* selector;
  } u;
};

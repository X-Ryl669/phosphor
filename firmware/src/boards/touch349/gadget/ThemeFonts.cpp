#ifdef BOARD_TOUCH349
#include "ThemeFonts.h"

// The machine fonts carry only the Turkish accented glyphs; French, Italian and the other Latin-1 accents have no
// glyph in them. Without a fallback those code points draw as "?", so an accented letter falls back to its plain
// base letter, as the VFD look drops the accents it cannot draw.
static uint32_t plainLetter(uint32_t cp)
{
  if (cp >= 0xC0 && cp <= 0xFF) {
    static const char BASE[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTs"
                               "AAAAAAACEEEEIIIIDNOOOOO/OUUUUYTy";
    return (uint32_t)(unsigned char)BASE[cp - 0xC0];  // × and ÷ become x and /
  }
  if (cp == 0xAB || cp == 0xBB) return '"';  // « »
  if (cp == 0x152) return 'O';               // Œ
  if (cp == 0x153) return 'o';               // œ
  return cp;
}

static const uint8_t *c64Rows(uint32_t cp)
{
  const uint8_t *r = theme_fonts::c64_rows(cp);
  if (!r) {
    uint32_t plain = plainLetter(cp);
    if (plain != cp) r = theme_fonts::c64_rows(plain);
  }
  return r;
}

static const uint8_t *amigaRows(uint32_t cp)
{
  const uint8_t *r = theme_fonts::amiga_rows(cp);
  if (!r) {
    uint32_t plain = plainLetter(cp);
    if (plain != cp) r = theme_fonts::amiga_rows(plain);
  }
  return r;
}

const vfd::Font C64_FONT = { 8, 8, 8, 0, c64Rows };
const vfd::Font AMIGA_FONT = { 8, 8, 8, 0, amigaRows };
#endif
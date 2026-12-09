#pragma once

#ifdef XIAOKE_PREVIEW_ELEMENTS
enum class PreviewGlyphSource { native, solid, scaled, missing };
extern bool preview_glyph_audit_enabled;
void preview_glyph(unsigned codepoint, int size, PreviewGlyphSource source,
                   int x, int y, bool screen_clipped, bool window_clipped,
                   unsigned painted, unsigned contrasting);

// Coordinates are half-open. The preview records semantic elements alongside
// actual text and shapes sent to the framebuffer.
void preview_element(const char *kind, int x, int y, int width, int height,
                     const char *text = "", int size = 0, int color = -1,
                     int selected = -1);
#else
inline void preview_element(const char *, int, int, int, int, const char * = "",
                            int = 0, int = -1, int = -1) {}
#endif

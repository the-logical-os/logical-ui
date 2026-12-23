#pragma once

#include <logical-ui/Export.hpp>
#include <logical-ui/Types.hpp>

#include <cairo/cairo.h>
#include <memory>
#include <string>

namespace lui {

struct LUI_API MathLayout {
  double width = 0.0;   // scaled display width in px
  double ascent = 0.0;  // scaled ascent above math baseline in px
  double descent = 0.0; // scaled descent below math baseline in px
  double scale = 1.0;   // <= 1.0 auto-shrink factor to fit maxWidth
  double totalHeight() const { return ascent + descent; }

  struct Impl;
  std::shared_ptr<Impl> impl;
};

// Parse and lay out a LaTeX math expression into vector Cairo/Pango ops.
// Safe on incomplete/streaming LaTeX (never throws or hangs).
LUI_API std::shared_ptr<MathLayout> layoutLatexMath(const std::string &tex,
                                                    double fontSizePx,
                                                    bool displayMode,
                                                    double maxWidth = 0.0);

// Render a pre-laid-out MathLayout with its baseline at (x, baselineY).
LUI_API void drawMathLayout(cairo_t *cr, const MathLayout &ml, double x,
                            double baselineY, const Color &color);

// Convert inline LaTeX to clean Unicode Pango markup for plain markup callers.
LUI_API std::string latexInlineToFallbackMarkup(const std::string &tex);

// Release cached PangoContext / font descriptions on shutdown or theme reset.
LUI_API void clearLatexMathCaches();

} // namespace lui

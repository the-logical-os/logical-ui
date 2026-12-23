#pragma once

#include <logical-ui/Export.hpp>
#include <logical-ui/Types.hpp>

#include <cairo/cairo.h>
#include <cstdint>
#include <string>
#include <utility>

namespace lui {

enum class TextAlign { Left, Center, Right };

// UTF-8 & word-boundary text editing helpers
LUI_API std::string sanitizeUtf8(const std::string &in);
LUI_API size_t utf8SnapBack(const std::string &s, size_t pos);
LUI_API size_t utf8PrevChar(const std::string &s, size_t pos);
LUI_API size_t utf8NextChar(const std::string &s, size_t pos);
LUI_API size_t utf8PrevWord(const std::string &s, size_t pos);
LUI_API size_t utf8NextWord(const std::string &s, size_t pos);
LUI_API std::pair<size_t, size_t> utf8WordBoundsAt(const std::string &s,
                                                   size_t pos);

// Low-level Cairo & M3E drawing primitives
LUI_API void setColor(cairo_t *cr, const Color &c, double extraAlpha = 1.0);
LUI_API void roundedRectPath(cairo_t *cr, double x, double y, double w,
                             double h, double radius);

LUI_API void drawRoundedRect(cairo_t *cr, double x, double y, double w,
                             double h, double radius, const Color &fill,
                             const Color &border = Color{0, 0, 0, 0},
                             double borderWidth = 0.0);

LUI_API void drawSoftShadow(cairo_t *cr, double x, double y, double w, double h,
                            double radius, const Color &baseShadowColor,
                            double spread = 8.0, double offsetY = 2.0);

LUI_API void drawTopSpecularRim(cairo_t *cr, double x, double y, double w,
                                double h, double radius, bool darkmode,
                                double alpha = 1.0);

LUI_API void drawAuraBorder(cairo_t *cr, double x, double y, double w, double h,
                            double radius, double phaseRad, double intensity,
                            const Theme &theme);

LUI_API void drawExpressiveLoadingIndicator(cairo_t *cr, double cx, double cy,
                                            double radius, uint64_t nowMs,
                                            const Color &containerColor,
                                            const Color &shapeColor,
                                            double alpha = 1.0);

LUI_API void drawVerticalFadeEdge(cairo_t *cr, double x, double y, double w,
                                  double fadeH, const Color &bgColor,
                                  bool isTop, double alpha = 1.0);

LUI_API void drawScrollbar(cairo_t *cr, double x, double trackTop,
                           double trackHeight, double scrollY, double maxScrollY,
                           double viewportH, const Color &thumbColor,
                           double alpha = 1.0, double width = 3.5,
                           double minThumbH = 14.0);

LUI_API double caretBlinkAlpha(uint64_t nowMs, uint64_t originMs);

LUI_API Vec2 measureText(cairo_t *cr, const std::string &text,
                         const std::string &fontFamily, double fontSizePx,
                         int weight = 450);

LUI_API Vec2 measureTextWrapped(const std::string &text,
                                const std::string &fontFamily,
                                double fontSizePx, double maxWidth,
                                int weight = 450, bool isMarkup = false);

LUI_API void drawText(cairo_t *cr, const std::string &text,
                      const std::string &fontFamily, double fontSizePx,
                      const Color &color, double x, double y, double w,
                      double h, TextAlign align = TextAlign::Left,
                      bool elideMiddle = false, int weight = 450,
                      int maxLines = 1, bool wrap = false);

LUI_API double drawMarkupText(cairo_t *cr, const std::string &markup,
                              const std::string &fontFamily, double fontSizePx,
                              const Color &color, double x, double y, double w,
                              int weight = 450);

LUI_API void drawMaterialSymbol(cairo_t *cr, const std::string &symbolName,
                                double iconSizePx, const Color &color,
                                double centerX, double centerY,
                                bool filled = false);

LUI_API void drawSurfaceScaled(cairo_t *cr, cairo_surface_t *surf, double x,
                               double y, double w, double h,
                               double radius = 0.0, double alpha = 1.0);

LUI_API void drawRipple(cairo_t *cr, const Rect &r, double cornerRadius,
                        const RippleState &rp, const Color &tint);

LUI_API std::string escapePangoMarkup(const std::string &s);

LUI_API void clearRenderCaches();

// Encapsulates bounded ripple animation state, target rect, and tint.
class LUI_API RippleOverlay {
public:
  void trigger(const Rect &targetRect, double cornerRadius, double pointerX,
               double pointerY, const Color &tint, uint64_t nowMs);
  void release(uint64_t nowMs);
  bool update(uint64_t nowMs);
  bool running() const;
  bool active() const;
  void draw(cairo_t *cr) const;
  void clear();

  const Rect &rect() const { return rect_; }
  double cornerRadius() const { return cornerRadius_; }
  const Color &tint() const { return tint_; }

private:
  RippleState state_;
  Rect rect_{};
  double cornerRadius_ = 0.0;
  Color tint_{1.0, 1.0, 1.0, 1.0};
};

} // namespace lui

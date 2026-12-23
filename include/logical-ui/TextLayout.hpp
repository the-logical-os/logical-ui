#pragma once

#include <logical-ui/Export.hpp>
#include <logical-ui/Types.hpp>

#include <cairo/cairo.h>
#include <pango/pangocairo.h>
#include <string>
#include <utility>
#include <vector>

namespace lui {

// Canonical Pango-backed text layout for multiline and single-line editors.
class LUI_API InputTextLayout {
public:
  InputTextLayout() = default;
  InputTextLayout(InputTextLayout &&other) noexcept;
  InputTextLayout &operator=(InputTextLayout &&other) noexcept;
  InputTextLayout(const InputTextLayout &) = delete;
  InputTextLayout &operator=(const InputTextLayout &) = delete;
  ~InputTextLayout() { clear(); }

  void update(const std::string &text, const std::string &fontFamily,
              double fontSizePx, double maxWidth, int weight = 450,
              bool multiline = true, double spacingPx = 3.0);

  void clear();

  double totalWidth() const { return totalWidth_; }
  double totalHeight() const { return totalHeight_; }
  double lineHeight() const { return lineHeight_; }

  Rect caretRect(size_t byteIndex) const;
  std::vector<Rect> selectionRects(size_t selStart, size_t selEnd) const;
  size_t hitTest(double localX, double localY) const;
  size_t moveVertically(size_t byteIndex, int deltaLines,
                        double preferredX) const;
  std::pair<size_t, size_t> visualLineBounds(size_t byteIndex) const;

  void draw(cairo_t *cr, double x, double y, const Color &color) const;

private:
  PangoLayout *layout_ = nullptr;
  std::string lastText_;
  std::string lastFont_;
  double lastFontSize_ = 0.0;
  double lastWidth_ = 0.0;
  int lastWeight_ = 0;
  bool lastMultiline_ = true;
  double lastSpacing_ = 3.0;
  double totalWidth_ = 0.0;
  double totalHeight_ = 0.0;
  double lineHeight_ = 21.0;
};

} // namespace lui

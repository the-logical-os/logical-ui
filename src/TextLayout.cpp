#include <logical-ui/Draw.hpp>
#include <logical-ui/TextLayout.hpp>

#include "Internal.hpp"

#include <algorithm>
#include <cmath>

namespace lui {

InputTextLayout::InputTextLayout(InputTextLayout &&other) noexcept
    : layout_(other.layout_), lastText_(std::move(other.lastText_)),
      lastFont_(std::move(other.lastFont_)), lastFontSize_(other.lastFontSize_),
      lastWidth_(other.lastWidth_), lastWeight_(other.lastWeight_),
      lastMultiline_(other.lastMultiline_), lastSpacing_(other.lastSpacing_),
      totalWidth_(other.totalWidth_), totalHeight_(other.totalHeight_),
      lineHeight_(other.lineHeight_) {
  other.layout_ = nullptr;
}

InputTextLayout &InputTextLayout::operator=(InputTextLayout &&other) noexcept {
  if (this != &other) {
    clear();
    layout_ = other.layout_;
    lastText_ = std::move(other.lastText_);
    lastFont_ = std::move(other.lastFont_);
    lastFontSize_ = other.lastFontSize_;
    lastWidth_ = other.lastWidth_;
    lastWeight_ = other.lastWeight_;
    lastMultiline_ = other.lastMultiline_;
    lastSpacing_ = other.lastSpacing_;
    totalWidth_ = other.totalWidth_;
    totalHeight_ = other.totalHeight_;
    lineHeight_ = other.lineHeight_;
    other.layout_ = nullptr;
  }
  return *this;
}

void InputTextLayout::clear() {
  if (layout_) {
    g_object_unref(layout_);
    layout_ = nullptr;
  }
  lastText_.clear();
  lastFont_.clear();
  lastFontSize_ = 0.0;
  lastWidth_ = 0.0;
  lastWeight_ = 0;
  lastMultiline_ = true;
  lastSpacing_ = 3.0;
  totalWidth_ = 0.0;
  totalHeight_ = 0.0;
  lineHeight_ = 21.0;
}

void InputTextLayout::update(const std::string &text,
                             const std::string &fontFamily, double fontSizePx,
                             double maxWidth, int weight, bool multiline,
                             double spacingPx) {
  if (layout_ && lastText_ == text && lastFont_ == fontFamily &&
      std::abs(lastFontSize_ - fontSizePx) < 0.01 &&
      std::abs(lastWidth_ - maxWidth) < 0.01 && lastWeight_ == weight &&
      lastMultiline_ == multiline &&
      std::abs(lastSpacing_ - spacingPx) < 0.01) {
    return;
  }

  lastText_ = text;
  lastFont_ = fontFamily;
  lastFontSize_ = fontSizePx;
  lastWidth_ = maxWidth;
  lastWeight_ = weight;
  lastMultiline_ = multiline;
  lastSpacing_ = spacingPx;

  if (!layout_) {
    layout_ = pango_layout_new(detail::sharedTextContext());
  }

  pango_layout_set_attributes(layout_, nullptr);
  pango_layout_set_ellipsize(layout_, PANGO_ELLIPSIZE_NONE);
  pango_layout_set_height(layout_, -1);
  pango_layout_set_alignment(layout_, PANGO_ALIGN_LEFT);
  pango_layout_set_font_description(
      layout_, detail::getCachedTextFontDesc(fontFamily, fontSizePx, weight));

  if (multiline) {
    pango_layout_set_single_paragraph_mode(layout_, FALSE);
    pango_layout_set_wrap(layout_, PANGO_WRAP_WORD_CHAR);
    pango_layout_set_width(
        layout_, static_cast<int>(std::max(10.0, maxWidth) * PANGO_SCALE));
    pango_layout_set_spacing(layout_,
                             static_cast<int>(spacingPx * PANGO_SCALE));
  } else {
    pango_layout_set_single_paragraph_mode(layout_, TRUE);
    pango_layout_set_width(layout_, -1);
    pango_layout_set_spacing(layout_, 0);
  }

  pango_layout_set_text(layout_, text.data(), static_cast<int>(text.size()));

  PangoRectangle log{};
  pango_layout_get_extents(layout_, nullptr, &log);
  totalWidth_ = static_cast<double>(log.width) / PANGO_SCALE;
  totalHeight_ = static_cast<double>(log.height) / PANGO_SCALE;

  double lh = 0.0;
  if (PangoLayoutLine *l0 = pango_layout_get_line_readonly(layout_, 0)) {
    PangoRectangle l0Rect{};
    pango_layout_line_get_extents(l0, nullptr, &l0Rect);
    lh = static_cast<double>(l0Rect.height) / PANGO_SCALE;
  }
  if (lh <= 1.0)
    lh = totalHeight_;
  if (lh <= 1.0)
    lh = measureText(nullptr, "Ag", fontFamily, fontSizePx, weight).y;
  lineHeight_ = std::max(14.0, lh);
}

Rect InputTextLayout::caretRect(size_t byteIndex) const {
  double lh = std::max(14.0, lineHeight_);
  if (!layout_)
    return {0.0, 0.0, 2.0, lh};

  size_t clamped = utf8SnapBack(lastText_, byteIndex);
  PangoRectangle pos{};
  pango_layout_index_to_pos(layout_, static_cast<int>(clamped), &pos);
  double x = static_cast<double>(pos.x) / PANGO_SCALE;
  double y = static_cast<double>(pos.y) / PANGO_SCALE;
  double h = static_cast<double>(pos.height) / PANGO_SCALE;
  if (h <= 1.0)
    h = lh;
  if (lastMultiline_ && lastWidth_ > 4.0)
    x = std::clamp(x, 0.0, std::max(0.0, lastWidth_ - 2.0));
  else
    x = std::max(0.0, x);
  return {x, y, 2.0, h};
}

std::vector<Rect> InputTextLayout::selectionRects(size_t selStart,
                                                  size_t selEnd) const {
  std::vector<Rect> rects;
  size_t s = utf8SnapBack(lastText_, std::min(selStart, selEnd));
  size_t e = utf8SnapBack(lastText_, std::max(selStart, selEnd));
  if (!layout_ || s >= e || lastText_.empty())
    return rects;

  PangoLayoutIter *iter = pango_layout_get_iter(layout_);
  if (!iter)
    return rects;

  do {
    PangoLayoutLine *line = pango_layout_iter_get_line_readonly(iter);
    if (!line)
      continue;
    int lineStart = std::max(0, line->start_index);
    int lineLen = std::max(0, line->length);
    size_t lineEnd =
        std::min(lastText_.size(), static_cast<size_t>(lineStart + lineLen));

    if (e <= static_cast<size_t>(lineStart))
      break;

    bool hasNewlineAfter =
        (lineEnd < lastText_.size() &&
         (lastText_[lineEnd] == '\n' || lastText_[lineEnd] == '\r'));
    bool crossesNewline = hasNewlineAfter && (s <= lineEnd) && (e > lineEnd);
    bool overlapsChars = (s < lineEnd) && (e > static_cast<size_t>(lineStart));

    if (overlapsChars || crossesNewline) {
      PangoRectangle logRect{};
      pango_layout_iter_get_line_extents(iter, nullptr, &logRect);
      double ly = static_cast<double>(logRect.y) / PANGO_SCALE;
      double lh =
          std::max(14.0, static_cast<double>(logRect.height) / PANGO_SCALE);

      int ovStart = std::clamp(static_cast<int>(s), lineStart,
                               static_cast<int>(lineEnd));
      int ovEnd = std::clamp(static_cast<int>(e), lineStart,
                             static_cast<int>(lineEnd));
      int px1 = 0, px2 = 0;
      pango_layout_line_index_to_x(line, ovStart, FALSE, &px1);
      pango_layout_line_index_to_x(line, ovEnd, FALSE, &px2);
      double x1 = static_cast<double>(std::min(px1, px2)) / PANGO_SCALE;
      double x2 = static_cast<double>(std::max(px1, px2)) / PANGO_SCALE;
      if (crossesNewline)
        x2 += 6.0;
      if (x2 - x1 > 0.5) {
        rects.push_back({x1, ly, x2 - x1, lh});
      }
    }
  } while (pango_layout_iter_next_line(iter));

  pango_layout_iter_free(iter);
  return rects;
}

size_t InputTextLayout::hitTest(double localX, double localY) const {
  if (!layout_ || lastText_.empty())
    return 0;
  if (localY < 0.0)
    return 0;
  if (localY >= totalHeight_)
    return lastText_.size();

  int index = 0;
  int trailing = 0;
  pango_layout_xy_to_index(
      layout_, static_cast<int>(std::max(0.0, localX) * PANGO_SCALE),
      static_cast<int>(std::max(0.0, localY) * PANGO_SCALE), &index, &trailing);

  size_t pos =
      utf8SnapBack(lastText_, static_cast<size_t>(std::max(0, index)));
  for (int t = 0; t < trailing && pos < lastText_.size(); ++t)
    pos = utf8NextChar(lastText_, pos);
  return std::min(pos, lastText_.size());
}

size_t InputTextLayout::moveVertically(size_t byteIndex, int deltaLines,
                                       double preferredX) const {
  if (!layout_ || lastText_.empty())
    return 0;

  size_t clamped = utf8SnapBack(lastText_, byteIndex);
  int lineIdx = 0;
  int xPos = 0;
  pango_layout_index_to_line_x(layout_, static_cast<int>(clamped), FALSE,
                               &lineIdx, &xPos);
  int lineCount = pango_layout_get_line_count(layout_);
  int targetLine = lineIdx + deltaLines;
  if (targetLine < 0)
    return 0;
  if (targetLine >= lineCount)
    return lastText_.size();

  double targetX =
      (preferredX >= 0.0) ? preferredX : (static_cast<double>(xPos) / PANGO_SCALE);
  double midY = 0.0;
  PangoLayoutIter *iter = pango_layout_get_iter(layout_);
  if (iter) {
    for (int i = 0; i < targetLine; ++i) {
      if (!pango_layout_iter_next_line(iter))
        break;
    }
    PangoRectangle logRect{};
    pango_layout_iter_get_line_extents(iter, nullptr, &logRect);
    midY = (static_cast<double>(logRect.y) +
            static_cast<double>(logRect.height) * 0.5) /
           PANGO_SCALE;
    pango_layout_iter_free(iter);
  }
  return hitTest(targetX,
                 std::clamp(midY, 0.0, std::max(0.0, totalHeight_ - 0.1)));
}

std::pair<size_t, size_t>
InputTextLayout::visualLineBounds(size_t byteIndex) const {
  if (!layout_ || lastText_.empty())
    return {0, 0};

  size_t clamped = utf8SnapBack(lastText_, byteIndex);
  int lineIdx = 0;
  int xPos = 0;
  pango_layout_index_to_line_x(layout_, static_cast<int>(clamped), FALSE,
                               &lineIdx, &xPos);
  PangoLayoutLine *line = pango_layout_get_line_readonly(layout_, lineIdx);
  if (!line)
    return {0, lastText_.size()};
  size_t start = static_cast<size_t>(std::max(0, line->start_index));
  size_t end = std::min(lastText_.size(),
                        start + static_cast<size_t>(std::max(0, line->length)));
  return {start, end};
}

void InputTextLayout::draw(cairo_t *cr, double x, double y,
                           const Color &color) const {
  if (!layout_ || lastText_.empty() || color.a <= 0.001)
    return;
  cairo_save(cr);
  setColor(cr, color);
  cairo_move_to(cr, x, y);
  pango_cairo_show_layout(cr, layout_);
  cairo_restore(cr);
}

} // namespace lui

#include <logical-ui/Draw.hpp>
#include <logical-ui/Widgets.hpp>

#include <algorithm>
#include <cmath>

namespace lui {

void drawCard(cairo_t *cr, const CardProps &p) {
  double a = Color::clamp01(p.alpha);
  if (p.rect.w <= 0.0 || p.rect.h <= 0.0 || a <= 0.003)
    return;
  if (p.shadowColor.a > 0.001 && p.shadowSpread > 0.0) {
    drawSoftShadow(cr, p.rect.x, p.rect.y, p.rect.w, p.rect.h, p.cornerRadius,
                   p.shadowColor.withAlpha(p.shadowColor.a * a), p.shadowSpread,
                   p.shadowOffsetY);
  }
  drawRoundedRect(cr, p.rect.x, p.rect.y, p.rect.w, p.rect.h, p.cornerRadius,
                  p.background.withAlpha(p.background.a * a),
                  p.borderColor.withAlpha(p.borderColor.a * a), p.borderWidth);
  if (p.specularRim) {
    drawTopSpecularRim(cr, p.rect.x, p.rect.y, p.rect.w, p.rect.h,
                       p.cornerRadius, p.darkmode, a);
  }
}

double drawButton(cairo_t *cr, const Theme &theme, const ButtonProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return r.h * 0.5;

  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.25, 1.25);
  double stMix = std::max(0.08 * hov, 0.14 * std::max(0.0, prs));

  Color bg{0, 0, 0, 0};
  Color fg = m3.m3primary;
  Color border{0, 0, 0, 0};
  double borderW = 0.0;

  switch (p.style) {
  case ButtonStyle::Filled:
    bg = (stMix > 0.002) ? Color::mix(m3.m3onPrimary, m3.m3primary, stMix)
                         : m3.m3primary;
    fg = m3.m3onPrimary;
    break;
  case ButtonStyle::Tonal:
    bg = (stMix > 0.002)
             ? Color::mix(m3.m3onSecondaryContainer, m3.m3secondaryContainer,
                          stMix)
             : m3.m3secondaryContainer;
    fg = m3.m3onSecondaryContainer;
    break;
  case ButtonStyle::Outlined:
    if (stMix > 0.002)
      bg = m3.m3primary.withAlpha(stMix);
    fg = m3.m3primary;
    border = m3.m3outline;
    borderW = 1.0;
    break;
  case ButtonStyle::Text:
    if (stMix > 0.002)
      bg = m3.m3onSurface.withAlpha(stMix);
    fg = m3.m3onSurfaceVariant;
    break;
  }

  double baseR = r.h * 0.5;
  double squircleR = std::min(p.maxSquircleRadius, baseR);
  double corner =
      baseR + (squircleR - baseR) * std::clamp(std::max(0.0, prs), 0.0, 1.0);
  double sc = 1.0 - 0.045 * prs + 0.01 * hov;

  cairo_save(cr);
  double cx = r.x + r.w * 0.5;
  double cy = r.y + r.h * 0.5;
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, sc, sc);
  cairo_translate(cr, -cx, -cy);

  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, bg.withAlpha(bg.a * a),
                  border.withAlpha(border.a * a), borderW);

  if (!p.icon.empty() && !p.label.empty()) {
    Vec2 tw = measureText(cr, p.label, theme.fontMain, p.fontSize, p.fontWeight);
    double padGap = p.iconSize + 6.0;
    double totalW = padGap + tw.x;
    double sx = r.x + (r.w - totalW) * 0.5;
    drawMaterialSymbol(cr, p.icon, p.iconSize, fg.withAlpha(a),
                       sx + p.iconSize * 0.5, cy, p.iconFilled);
    drawText(cr, p.label, theme.fontMain, p.fontSize, fg.withAlpha(a),
             sx + padGap, r.y, tw.x + 8.0, r.h, TextAlign::Left, false,
             p.fontWeight);
  } else if (!p.icon.empty()) {
    double isz = (p.iconSize > 0.0) ? p.iconSize : 20.0;
    drawMaterialSymbol(cr, p.icon, isz, fg.withAlpha(a), cx, cy, p.iconFilled);
  } else if (!p.label.empty()) {
    double px = std::min(16.0, r.w * 0.15);
    drawText(cr, p.label, theme.fontMain, p.fontSize, fg.withAlpha(a),
             r.x + px, r.y, std::max(4.0, r.w - px * 2.0), r.h,
             TextAlign::Center, false, p.fontWeight);
  }
  cairo_restore(cr);
  return corner;
}

double drawIconButton(cairo_t *cr, const Theme &theme,
                      const IconButtonProps &p) {
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return r.h * 0.5;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.25, 1.25);
  double act = Color::clamp01(p.activeFrac);

  double baseR = r.h * 0.5;
  double squircleR = std::min(10.0, baseR);
  double morphT =
      std::clamp(std::max(act * 0.45, std::max(0.0, prs)), 0.0, 1.0);
  double cornerR = baseR + (squircleR - baseR) * morphT;
  double scale = 1.0 - 0.08 * prs + 0.018 * hov;

  Color bg = Color::mix(c.colSecondaryContainer, Color{0, 0, 0, 0}, act);
  Color fg = p.useThemeIconColor
                 ? Color::mix(c.colOnSecondaryContainer, c.colOnLayer1, act)
                 : p.iconColor;

  cairo_save(cr);
  double cx = r.x + r.w * 0.5;
  double cy = r.y + r.h * 0.5;
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, scale, scale);
  cairo_translate(cr, -cx, -cy);

  if (bg.a > 0.004) {
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, cornerR,
                    bg.withAlpha(bg.a * a));
  }
  if (hov > 0.005 || prs > 0.005) {
    double stateA = std::max(hov * 0.09, std::max(0.0, prs) * 0.14);
    Color stateTint = (act > 0.5) ? m3.m3onSecondaryContainer : m3.m3onSurface;
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, cornerR,
                    stateTint.withAlpha(stateA * a));
  }
  drawMaterialSymbol(cr, p.icon, p.iconSize, fg.withAlpha(fg.a * a), cx, cy,
                     p.filled);
  cairo_restore(cr);
  return cornerR;
}

double drawMorphFab(cairo_t *cr, const Theme &theme, const MorphFabProps &p) {
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return r.h * 0.5;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.25, 1.25);
  double activeT = Color::clamp01(p.activeFrac);
  double readyT = Color::clamp01(p.readyFrac);
  bool interactive = (readyT >= 0.1 || activeT >= 0.1);
  double effHov = interactive ? hov : (hov * 0.35);
  double effPrs = interactive ? prs : (prs * 0.35);

  Color readyBg = Color::mix(c.colPrimary, c.colLayer2, readyT);
  Color bg = Color::mix(c.colError, readyBg, activeT);
  if (effHov > 0.005 || effPrs > 0.005) {
    Color hoverTint = (activeT > 0.5)
                          ? m3.m3onError
                          : ((readyT > 0.5) ? m3.m3onPrimary : m3.m3onSurface);
    bg = Color::mix(hoverTint, bg,
                    0.10 * effHov + 0.08 * std::max(0.0, effPrs));
  }
  Color readyFg = Color::mix(c.colOnPrimary, c.colSubtext, readyT);
  Color fg = Color::mix(m3.m3onError, readyFg, activeT);

  double baseR = r.h * 0.5;
  double morphT = std::clamp(std::max(activeT, std::max(0.0, effPrs) * 0.7),
                             0.0, 1.0);
  double corner = baseR + (p.morphCornerRadius - baseR) * morphT;
  double sc = 1.0 - 0.085 * effPrs + 0.025 * effHov;

  cairo_save(cr);
  double cx = r.x + r.w * 0.5;
  double cy = r.y + r.h * 0.5;
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, sc, sc);
  cairo_translate(cr, -cx, -cy);

  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, bg.withAlpha(a));
  if (1.0 - activeT > 0.02 && !p.idleIcon.empty()) {
    drawMaterialSymbol(cr, p.idleIcon, p.iconSize,
                       fg.withAlpha(a * (1.0 - activeT)), cx, cy, false);
  }
  if (activeT > 0.02 && !p.activeIcon.empty()) {
    drawMaterialSymbol(cr, p.activeIcon, p.iconSize, fg.withAlpha(a * activeT),
                       cx, cy, true);
  }
  cairo_restore(cr);
  return corner;
}

double drawDropdownTrigger(cairo_t *cr, const Theme &theme,
                           const DropdownTriggerProps &p) {
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return r.h * 0.5;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.25, 1.25);
  double menuT = Color::clamp01(p.openFrac);

  Color basePill =
      Color::mix(c.colSecondaryContainer, m3.m3surfaceContainerHigh, menuT);
  Color pillBg = Color::mix(m3.m3onSurface, basePill,
                            0.08 * hov + 0.08 * std::max(0.0, prs));
  double baseR = r.h * 0.5;
  double corner = baseR + (12.0 - baseR) *
                              std::clamp(std::max(menuT * 0.35, std::max(0.0, prs)),
                                         0.0, 1.0);
  double sc = 1.0 - 0.045 * prs + 0.012 * hov;

  cairo_save(cr);
  double cx = r.x + r.w * 0.5;
  double cy = r.y + r.h * 0.5;
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, sc, sc);
  cairo_translate(cr, -cx, -cy);

  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, pillBg.withAlpha(a),
                  c.colOutlineVariant.withAlpha((0.35 + 0.25 * menuT) * a),
                  1.0);
  if (!p.leadingIcon.empty()) {
    drawMaterialSymbol(cr, p.leadingIcon, 15.0, c.colPrimary.withAlpha(a),
                       r.x + 16.0, cy, true);
  }
  double textStart = p.leadingIcon.empty() ? (r.x + 12.0) : (r.x + 28.0);
  drawText(cr, p.label, theme.fontMain, theme.fontSmaller,
           c.colOnLayer0.withAlpha(a), textStart, r.y,
           std::max(20.0, r.x + r.w - 20.0 - textStart), r.h, TextAlign::Left,
           false, 500);

  cairo_save(cr);
  double chx = r.x + r.w - 14.0;
  cairo_translate(cr, chx, cy);
  cairo_rotate(cr, p.chevronProgress * 3.14159265358979323846);
  drawMaterialSymbol(cr, "expand_more", 16.0, c.colOnLayer1.withAlpha(a), 0.0,
                     0.0);
  cairo_restore(cr);
  cairo_restore(cr);
  return corner;
}

Rect computeMenuLayout(const Rect &anchor, size_t itemCount, double width,
                       double itemHeight, bool openUpward,
                       std::vector<Rect> &outItemRects, double padding,
                       double gapY) {
  size_t count = std::max<size_t>(1, itemCount);
  double menuH = static_cast<double>(count) * itemHeight + padding * 2.0;
  double menuX = anchor.x;
  double menuY = openUpward ? (anchor.y - menuH - gapY)
                            : (anchor.y + anchor.h + gapY);
  outItemRects.resize(itemCount);
  for (size_t i = 0; i < itemCount; ++i) {
    outItemRects[i] = {menuX + padding, menuY + padding + i * itemHeight,
                       width - padding * 2.0, itemHeight};
  }
  return {menuX, menuY, width, menuH};
}

void drawMenu(cairo_t *cr, const Theme &theme, const MenuProps &p) {
  double t = Color::clamp01(p.openAlpha);
  if (t <= 0.004 || p.rect.w <= 0.0 || p.rect.h <= 0.0)
    return;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;

  double sc = 0.88 + 0.12 * t;
  double slideY = (1.0 - t) * (p.openUpward ? 10.0 : -10.0);
  double anchorX = r.x + std::min(60.0, r.w * 0.25);
  double anchorY = p.openUpward ? (r.y + r.h) : r.y;

  cairo_save(cr);
  cairo_translate(cr, anchorX, anchorY + slideY);
  cairo_scale(cr, sc, sc);
  cairo_translate(cr, -anchorX, -anchorY);

  drawCard(cr,
           {r,
            22.0,
            Color::mix(m3.m3surfaceContainerHigh, c.colLayer0Base, 0.85)
                .withAlpha(0.98),
            c.colLayer0Border,
            1.0,
            c.colShadow,
            13.0,
            5.0,
            p.darkmode,
            true,
            t});

  if (p.items.empty()) {
    if (!p.emptyText.empty()) {
      drawText(cr, p.emptyText, theme.fontMain, theme.fontSmaller,
               c.colSubtext.withAlpha(t), r.x + 12.0, r.y, r.w - 24.0, r.h,
               TextAlign::Center);
    }
    cairo_restore(cr);
    return;
  }

  for (size_t i = 0; i < p.items.size() && i < p.itemRects.size(); ++i) {
    const MenuItem &item = p.items[i];
    const Rect &ir = p.itemRects[i];
    double hov = Color::clamp01(item.hover);
    double prs = std::clamp(item.press, -0.2, 1.2);

    Color baseBg = item.selected ? c.colSecondaryContainer : Color{0, 0, 0, 0};
    double itemCorner =
        14.0 - 4.0 * std::clamp(std::max(0.0, prs), 0.0, 1.0);
    double itemScale = 1.0 - 0.025 * prs;

    cairo_save(cr);
    double icx = ir.x + ir.w * 0.5;
    double icy = ir.y + ir.h * 0.5;
    cairo_translate(cr, icx, icy);
    cairo_scale(cr, itemScale, itemScale);
    cairo_translate(cr, -icx, -icy);

    if (baseBg.a > 0.004) {
      drawRoundedRect(cr, ir.x, ir.y, ir.w, ir.h, itemCorner,
                      baseBg.withAlpha(baseBg.a * t));
    }
    if (hov > 0.005 || prs > 0.005) {
      double stA = std::max(hov * 0.09, std::max(0.0, prs) * 0.14);
      Color stateTint =
          item.selected ? m3.m3onSecondaryContainer : m3.m3onSurface;
      drawRoundedRect(cr, ir.x, ir.y, ir.w, ir.h, itemCorner,
                      stateTint.withAlpha(stA * t));
    }

    drawMaterialSymbol(
        cr, item.selected ? "check" : "auto_awesome", 16.0,
        (item.selected ? c.colPrimary : c.colOnLayer1).withAlpha(t),
        ir.x + 18.0, icy, item.selected);
    Color lblCol = (item.selected ? c.colOnSecondaryContainer : c.colOnLayer0)
                       .withAlpha(t);
    if (!item.subtitle.empty()) {
      drawText(cr, item.label, theme.fontMain, 13.5, lblCol, ir.x + 36.0,
               ir.y + 5.0, ir.w - 44.0, 18.0, TextAlign::Left, false,
               item.selected ? 600 : 500);
      drawText(cr, item.subtitle, theme.fontMain, 11.5,
               m3.m3onSurfaceVariant.withAlpha(t), ir.x + 36.0, ir.y + 23.0,
               ir.w - 44.0, 16.0, TextAlign::Left, false, 450);
    } else {
      drawText(cr, item.label, theme.fontMain, 13.5, lblCol, ir.x + 36.0, ir.y,
               ir.w - 44.0, ir.h, TextAlign::Left, false,
               item.selected ? 600 : 500);
    }
    cairo_restore(cr);
  }
  cairo_restore(cr);
}

std::vector<Rect> computeSegmentedBarRects(const Rect &barRect, size_t count) {
  std::vector<Rect> out(count);
  if (count == 0)
    return out;
  double segW = barRect.w / static_cast<double>(count);
  for (size_t i = 0; i < count; ++i) {
    out[i] = {barRect.x + static_cast<double>(i) * segW, barRect.y, segW,
              barRect.h};
  }
  return out;
}

void drawSegmentedBar(cairo_t *cr, const Theme &theme,
                      const SegmentedBarProps &p) {
  size_t count = p.options.size();
  if (count == 0 || p.rect.w <= 0.0 || p.rect.h <= 0.0 || p.alpha <= 0.003)
    return;

  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  double x = p.rect.x;
  double y = p.rect.y;
  double w = p.rect.w;
  double h = p.rect.h;
  double segW = w / static_cast<double>(count);
  double indPos =
      std::clamp(p.indicatorPos, -0.15, static_cast<double>(count) - 0.85);

  cairo_save(cr);
  roundedRectPath(cr, x, y, w, h, h * 0.5);
  cairo_clip(cr);

  for (size_t i = 0; i < count; ++i) {
    double hov = Color::clamp01(p.options[i].hover);
    double prs = std::clamp(p.options[i].press, -0.2, 1.2);
    double stMix = std::max(0.08 * hov, 0.14 * std::max(0.0, prs));
    if (stMix > 0.002 && i != p.selectedIndex) {
      setColor(cr, m3.m3onSurface.withAlpha(stMix), a);
      cairo_rectangle(cr, x + i * segW, y, segW, h);
      cairo_fill(cr);
    }
  }

  {
    double px = x + indPos * segW;
    double hov = 0.0;
    double prs = 0.0;
    if (p.selectedIndex < count) {
      hov = Color::clamp01(p.options[p.selectedIndex].hover);
      prs = std::clamp(p.options[p.selectedIndex].press, -0.2, 1.2);
    }
    double stMix = std::max(0.08 * hov, 0.12 * std::max(0.0, prs));
    Color indBg = (stMix > 0.002)
                      ? Color::mix(m3.m3onSecondaryContainer,
                                   m3.m3secondaryContainer, stMix)
                      : m3.m3secondaryContainer;
    setColor(cr, indBg, a);
    cairo_rectangle(cr, px, y, segW, h);
    cairo_fill(cr);
  }

  for (size_t i = 0; i < count; ++i) {
    Rect sr{x + i * segW, y, segW, h};
    bool selected = (i == p.selectedIndex);
    double selMix =
        Color::clamp01(1.0 - std::abs(indPos - static_cast<double>(i)));
    Color fg = Color::mix(m3.m3onSecondaryContainer, m3.m3onSurface, selMix)
                   .withAlpha(a);

    if (selected) {
      Vec2 tw = measureText(cr, p.options[i].label, theme.fontMain, 13.0, 500);
      double totalW = 18.0 + tw.x;
      double sx = sr.x + (sr.w - totalW) * 0.5;
      drawMaterialSymbol(cr, "check", 15.0, fg, sx + 7.0, sr.y + h * 0.5);
      drawText(cr, p.options[i].label, theme.fontMain, 13.0, fg, sx + 18.0,
               sr.y, tw.x + 4.0, h, TextAlign::Left, false, 500);
    } else {
      drawText(cr, p.options[i].label, theme.fontMain, 13.0, fg, sr.x + 4.0,
               sr.y, sr.w - 8.0, h, TextAlign::Center, false, 500);
    }

    if (i > 0) {
      setColor(cr, m3.m3outline.withAlpha(0.55), a);
      cairo_set_line_width(cr, 1.0);
      cairo_move_to(cr, sr.x + 0.5, sr.y);
      cairo_line_to(cr, sr.x + 0.5, sr.y + h);
      cairo_stroke(cr);
    }
  }
  cairo_restore(cr);

  drawRoundedRect(cr, x, y, w, h, h * 0.5, Color{0, 0, 0, 0},
                  m3.m3outline.withAlpha(a), 1.0);
}

std::vector<Rect> computeTogglePillRects(const Rect &pillRect, size_t count,
                                         double inset) {
  std::vector<Rect> out(count);
  if (count == 0)
    return out;
  double innerW = std::max(0.0, pillRect.w - inset * 2.0);
  double innerH = std::max(0.0, pillRect.h - inset * 2.0);
  double segW = innerW / static_cast<double>(count);
  for (size_t i = 0; i < count; ++i) {
    out[i] = {pillRect.x + inset + static_cast<double>(i) * segW,
              pillRect.y + inset, segW, innerH};
  }
  return out;
}

void drawTogglePill(cairo_t *cr, const Theme &theme,
                    const TogglePillProps &p) {
  size_t n = std::min(p.options.size(), p.segmentRects.size());
  if (n == 0 || p.rect.w <= 0.0 || p.rect.h <= 0.0 || p.alpha <= 0.003)
    return;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  const Rect &pr = p.rect;

  drawRoundedRect(cr, pr.x, pr.y, pr.w, pr.h, pr.h * 0.5,
                  m3.m3surfaceContainerHigh.withAlpha(0.95 * a),
                  c.colOutlineVariant.withAlpha(0.28 * a), 1.0);

  double slideT = std::clamp(p.slideFrac, 0.0, static_cast<double>(n - 1));
  double segW = p.segmentRects[0].w;
  double segH = p.segmentRects[0].h;
  double thumbX = p.segmentRects[0].x + slideT * segW;
  double thumbY = p.segmentRects[0].y;

  for (size_t i = 0; i < n; ++i) {
    const Rect &sr = p.segmentRects[i];
    double hov = Color::clamp01(p.options[i].hover);
    double prs = std::clamp(p.options[i].press, -0.2, 1.2);
    if (hov > 0.005 || prs > 0.005) {
      double stA = std::max(hov * 0.07, std::max(0.0, prs) * 0.12);
      drawRoundedRect(cr, sr.x, sr.y, sr.w, sr.h, sr.h * 0.5,
                      m3.m3onSurface.withAlpha(stA * a));
    }
  }

  double activePrs =
      (p.activeIndex < n) ? std::clamp(p.options[p.activeIndex].press, 0.0, 1.0)
                          : 0.0;
  double thumbR = (segH * 0.5) - 3.0 * activePrs;
  drawRoundedRect(cr, thumbX, thumbY, segW, segH, thumbR,
                  c.colSecondaryContainer.withAlpha(a));

  for (size_t i = 0; i < n; ++i) {
    const Rect &sr = p.segmentRects[i];
    const auto &opt = p.options[i];
    double activeT =
        Color::clamp01(1.0 - std::abs(slideT - static_cast<double>(i)));
    Color ic =
        Color::mix(c.colPrimary, c.colOnLayer1.withAlpha(0.78), activeT);
    Color tc = Color::mix(c.colOnSecondaryContainer,
                          c.colOnLayer1.withAlpha(0.78), activeT);
    double cy = sr.y + sr.h * 0.5;
    if (p.iconsOnly || opt.label.empty()) {
      drawMaterialSymbol(cr, opt.icon, 15.0, ic.withAlpha(ic.a * a),
                         sr.x + sr.w * 0.5, cy, activeT > 0.5);
    } else {
      drawMaterialSymbol(cr, opt.icon, 14.0, ic.withAlpha(ic.a * a),
                         sr.x + 13.0, cy, activeT > 0.5);
      drawText(cr, opt.label, theme.fontMain, theme.fontSmallest,
               tc.withAlpha(tc.a * a), sr.x + 22.0, sr.y, sr.w - 25.0, sr.h,
               TextAlign::Center, false, activeT > 0.5 ? 600 : 500);
    }
  }
}

void drawSwitch(cairo_t *cr, const Theme &theme, const SwitchProps &p) {
  const auto &m3 = theme.m3;
  const Rect &sw = p.rect;
  if (sw.w <= 0.0 || sw.h <= 0.0 || p.alpha <= 0.003)
    return;

  double a = Color::clamp01(p.alpha);
  double t = std::clamp(p.posT, -0.15, 1.15);
  double ct = Color::clamp01(p.colorT);
  double prs = std::clamp(p.press, -0.2, 1.2);

  Color trackBg = Color::mix(m3.m3primary, m3.m3surfaceContainerHigh, ct);
  Color trackBorder = m3.m3outline.withAlpha((1.0 - ct) * a);
  drawRoundedRect(cr, sw.x, sw.y, sw.w, sw.h, sw.h * 0.5, trackBg.withAlpha(a),
                  trackBorder, 2.0 * (1.0 - ct));

  double thumbH = 16.0 + 8.0 * ct + 2.0 * std::max(0.0, prs);
  double thumbW = thumbH + 5.0 * std::max(0.0, prs);
  double thumbCx = (sw.x + 16.0) + (sw.w - 32.0) * t;
  double thumbCy = sw.y + sw.h * 0.5;
  Color thumbCol = Color::mix(m3.m3onPrimary, m3.m3outline, ct);
  drawRoundedRect(cr, thumbCx - thumbW * 0.5, thumbCy - thumbH * 0.5, thumbW,
                  thumbH, thumbH * 0.5, thumbCol.withAlpha(a));
  if (ct > 0.2) {
    double chkAlpha = Color::clamp01((ct - 0.2) / 0.8) * a;
    drawMaterialSymbol(cr, "check", 14.0 * (0.65 + 0.35 * ct),
                       m3.m3primary.withAlpha(chkAlpha), thumbCx, thumbCy);
  }
}

double drawSwitchRow(cairo_t *cr, const Theme &theme, const SwitchRowProps &p) {
  const auto &m3 = theme.m3;
  const Rect &row = p.rect;
  if (row.w <= 0.0 || row.h <= 0.0 || p.alpha <= 0.003)
    return 20.0;

  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.2, 1.2);
  double stMix = std::max(0.08 * hov, 0.14 * std::max(0.0, prs));
  Color rowBg = (stMix > 0.002)
                    ? Color::mix(m3.m3onSurface, m3.m3surfaceContainer, stMix)
                    : m3.m3surfaceContainer;
  double rowCorner = 20.0 - 4.0 * std::clamp(std::max(0.0, prs), 0.0, 1.0);
  drawRoundedRect(cr, row.x, row.y, row.w, row.h, rowCorner,
                  rowBg.withAlpha(a));

  drawText(cr, p.title, theme.fontMain, 14.5, m3.m3onSurface.withAlpha(a),
           row.x + 20.0, row.y + 13.0, row.w - 98.0, 22.0, TextAlign::Left,
           false, 500);
  drawText(cr, p.subtitle, theme.fontMain, 12.5,
           m3.m3onSurfaceVariant.withAlpha(a), row.x + 20.0, row.y + 37.0,
           row.w - 98.0, 18.0, TextAlign::Left, false, 450);

  drawSwitch(cr, theme,
             {{row.x + row.w - 72.0, row.y + (row.h - 32.0) * 0.5, 52.0, 32.0},
              p.posT,
              p.colorT,
              p.press,
              a});
  return rowCorner;
}

StepperRowLayout computeStepperRowLayout(double x, double y, double w,
                                         double h) {
  StepperRowLayout lay;
  lay.rowRect = {x, y, w, h};
  double btnY = y + (h - 36.0) * 0.5;
  lay.minusRect = {x + w - 152.0, btnY, 36.0, 36.0};
  lay.valueRect = {x + w - 112.0, y, 60.0, h};
  lay.plusRect = {x + w - 48.0, btnY, 36.0, 36.0};
  return lay;
}

void drawStepperRow(cairo_t *cr, const Theme &theme, const StepperRowProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.layout.rowRect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return;

  double a = Color::clamp01(p.alpha);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, 20.0,
                  m3.m3surfaceContainer.withAlpha(a));
  drawText(cr, p.title, theme.fontMain, 14.5, m3.m3onSurface.withAlpha(a),
           r.x + 20.0, r.y, std::max(40.0, r.w - 190.0), r.h, TextAlign::Left,
           false, 500);

  drawButton(cr, theme,
             {p.layout.minusRect, "", "remove", ButtonStyle::Tonal,
              p.minusHover, p.minusPress, a});
  drawText(cr, p.valueText, theme.fontMain, 14.0, m3.m3onSurface.withAlpha(a),
           p.layout.valueRect.x, p.layout.valueRect.y, p.layout.valueRect.w,
           p.layout.valueRect.h, TextAlign::Center, false, 500);
  drawButton(cr, theme,
             {p.layout.plusRect, "", "add", ButtonStyle::Tonal, p.plusHover,
              p.plusPress, a});
}

void drawTextField(cairo_t *cr, const Theme &theme, const TextFieldProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return;

  double a = Color::clamp01(p.alpha);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, 14.0,
                  p.focused ? m3.m3surfaceContainer.withAlpha(0.35 * a)
                            : Color{0, 0, 0, 0},
                  (p.focused ? m3.m3primary : m3.m3outline).withAlpha(a),
                  p.focused ? 2.0 : 1.0);

  Vec2 lw = measureText(cr, p.label, theme.fontMain, 12.0, 500);
  drawRoundedRect(cr, r.x + 12.0, r.y - 8.0, lw.x + 10.0, 16.0, 4.0,
                  m3.m3surface.withAlpha(a));
  drawText(cr, p.label, theme.fontMain, 12.0,
           (p.focused ? m3.m3primary : m3.m3onSurfaceVariant).withAlpha(a),
           r.x + 17.0, r.y - 8.0, lw.x + 4.0, 16.0, TextAlign::Left, false,
           500);

  double innerX = r.x + 16.0;
  double innerW = std::max(20.0, r.w - 32.0);

  if (p.focused && p.layout) {
    double textY = r.y + (r.h - p.layout->lineHeight()) * 0.5;
    cairo_save(cr);
    cairo_rectangle(cr, innerX - 2.0, r.y + 4.0, innerW + 4.0, r.h - 8.0);
    cairo_clip(cr);

    if (p.displayText.empty()) {
      drawText(cr, p.placeholder, theme.fontMain, 14.0,
               m3.m3onSurfaceVariant.withAlpha(0.6 * a), innerX, r.y, innerW,
               r.h);
    } else {
      if (p.hasSelection) {
        auto rects =
            p.layout->selectionRects(p.selStartDisplay, p.selEndDisplay);
        Color selBg = m3.m3primary.withAlpha(0.28 * a);
        for (const auto &sr : rects) {
          drawRoundedRect(cr, innerX + sr.x - p.scrollX, textY + sr.y, sr.w,
                          sr.h, 4.0, selBg);
        }
      }
      p.layout->draw(cr, innerX - p.scrollX, textY,
                     m3.m3onSurface.withAlpha(a));
    }

    if (!p.hasSelection && p.caretAlpha > 0.01) {
      Rect cRect = p.layout->caretRect(p.caretDisplayPos);
      double cx = innerX + cRect.x - p.scrollX;
      drawRoundedRect(cr, cx, r.y + 12.0, 2.0, std::max(8.0, r.h - 24.0), 1.0,
                      m3.m3primary.withAlpha(p.caretAlpha * a));
    }
    cairo_restore(cr);
  } else {
    if (p.displayText.empty()) {
      drawText(cr, p.placeholder, theme.fontMain, 14.0,
               m3.m3onSurfaceVariant.withAlpha(0.6 * a), innerX, r.y, innerW,
               r.h);
    } else {
      drawText(cr, p.displayText, theme.fontMain, 14.0,
               m3.m3onSurface.withAlpha(a), innerX, r.y, innerW, r.h,
               TextAlign::Left, true, 450);
    }
  }
}

std::vector<NavRailItemRects>
computeNavRailRects(double width, double startY, size_t itemCount,
                    double itemPitch) {
  std::vector<NavRailItemRects> out(itemCount);
  double pillX = (width - 56.0) * 0.5;
  double y = startY;
  for (size_t i = 0; i < itemCount; ++i) {
    out[i].hitRect = {8.0, y, std::max(8.0, width - 16.0), 58.0};
    out[i].pillRect = {pillX, y, 56.0, 32.0};
    out[i].labelY = y + 38.0;
    y += itemPitch;
  }
  return out;
}

void drawNavRail(cairo_t *cr, const Theme &theme, const NavRailProps &p) {
  if (p.width <= 0.0 || p.height <= 0.0 || p.alpha <= 0.003)
    return;

  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);

  drawRoundedRect(cr, 0.0, 0.0, p.width, p.height, 0.0,
                  m3.m3surfaceContainerLow.withAlpha(a));
  setColor(cr, m3.m3outlineVariant, 0.25 * a);
  cairo_set_line_width(cr, 1.0);
  cairo_move_to(cr, p.width - 0.5, 0.0);
  cairo_line_to(cr, p.width - 0.5, p.height);
  cairo_stroke(cr);

  auto rects = computeNavRailRects(p.width, p.startY, p.items.size(),
                                   p.itemPitch);
  double activeY = (p.activePillY >= 1.0) ? p.activePillY : p.startY;
  drawRoundedRect(cr, (p.width - 56.0) * 0.5, activeY, 56.0, 32.0, 16.0,
                  m3.m3secondaryContainer.withAlpha(a));

  for (size_t i = 0; i < p.items.size(); ++i) {
    const NavRailItem &it = p.items[i];
    const Rect &pill = rects[i].pillRect;
    double hov = Color::clamp01(it.hover);
    double prs = std::clamp(it.press, -0.2, 1.2);

    double stMix = std::max(0.08 * hov, 0.14 * std::max(0.0, prs));
    if (stMix > 0.002) {
      drawRoundedRect(cr, pill.x, pill.y, pill.w, pill.h, 16.0,
                      m3.m3onSurface.withAlpha(stMix * a));
    }

    double itemScale = 1.0 - 0.05 * prs + 0.01 * hov;
    cairo_save(cr);
    double icx = pill.x + pill.w * 0.5;
    double icy = pill.y + pill.h * 0.5;
    cairo_translate(cr, icx, icy);
    cairo_scale(cr, itemScale, itemScale);
    cairo_translate(cr, -icx, -icy);
    drawMaterialSymbol(
        cr, it.icon, 22.0,
        (it.active ? m3.m3onSecondaryContainer : m3.m3onSurfaceVariant)
            .withAlpha(a),
        icx, icy, it.active);
    cairo_restore(cr);

    drawText(cr, it.label, theme.fontMain, 12.0,
             (it.active ? m3.m3onSurface : m3.m3onSurfaceVariant).withAlpha(a),
             0.0, rects[i].labelY, p.width, 16.0, TextAlign::Center, false,
             it.active ? 600 : 500);
  }
}

void drawSnackbar(cairo_t *cr, const Theme &theme, const SnackbarProps &p) {
  if (p.text.empty() || p.showAnim <= 0.01 || p.rect.w <= 0.0 ||
      p.rect.h <= 0.0) {
    return;
  }
  const auto &m3 = theme.m3;
  double slide = (1.0 - p.showAnim) * 20.0;
  double alpha = Color::clamp01(p.showAnim * 1.4);
  Color bg =
      (p.isError ? m3.m3errorContainer : m3.m3inverseSurface).withAlpha(alpha);
  Color fg = (p.isError ? m3.m3onErrorContainer : m3.m3inverseOnSurface)
                 .withAlpha(alpha);
  double sy = p.rect.y + slide;
  drawRoundedRect(cr, p.rect.x, sy, p.rect.w, p.rect.h, 12.0, bg);
  drawText(cr, p.text, theme.fontMain, 13.0, fg, p.rect.x + 16.0, sy,
           std::max(10.0, p.rect.w - 32.0), p.rect.h, TextAlign::Left, false,
           500);
}

double drawListRow(cairo_t *cr, const Theme &theme, const ListRowProps &p) {
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return 14.0;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.2, 1.2);

  Color baseBg = p.active ? c.colSecondaryContainer
                          : m3.m3surfaceContainerLow.withAlpha(0.55);
  double corner = 14.0 - 4.0 * std::clamp(std::max(0.0, prs), 0.0, 1.0);
  double sc = 1.0 - 0.015 * prs;

  cairo_save(cr);
  double rcx = r.x + r.w * 0.5;
  double rcy = r.y + r.h * 0.5;
  cairo_translate(cr, rcx, rcy);
  cairo_scale(cr, sc, sc);
  cairo_translate(cr, -rcx, -rcy);

  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner,
                  baseBg.withAlpha(baseBg.a * a));
  if (hov > 0.005 || prs > 0.005) {
    double stA = std::max(hov * 0.08, std::max(0.0, prs) * 0.12);
    Color stateTint = p.active ? m3.m3onSecondaryContainer : m3.m3onSurface;
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner,
                    stateTint.withAlpha(stA * a));
  }

  const std::string &sym = p.active ? p.activeIcon : p.icon;
  if (!sym.empty()) {
    drawMaterialSymbol(cr, sym, 16.0,
                       (p.active ? c.colPrimary : c.colOnLayer1).withAlpha(a),
                       r.x + 20.0, rcy, p.active);
  }

  double tw = (!p.trailingText.empty() && p.trailingWidth > 0.0)
                  ? p.trailingWidth
                  : 0.0;
  drawText(cr, p.title, theme.fontMain, 13.5,
           (p.active ? c.colOnSecondaryContainer : c.colOnLayer0).withAlpha(a),
           r.x + 38.0, r.y, std::max(20.0, r.w - 48.0 - tw), r.h,
           TextAlign::Left, false, p.active ? 600 : 500);
  if (tw > 0.0) {
    drawText(cr, p.trailingText, theme.fontMain, 11.5,
             m3.m3onSurfaceVariant.withAlpha(a), r.x + r.w - tw - 8.0, r.y, tw,
             r.h, TextAlign::Right, false, 450);
  }
  cairo_restore(cr);
  return corner;
}

double drawActionCard(cairo_t *cr, const Theme &theme, const ActionCardProps &p) {
  const Rect &r = p.rect;
  if (r.w <= 0.0 || r.h <= 0.0 || p.alpha <= 0.003)
    return 16.0;

  const auto &c = theme.colors;
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  double hov = Color::clamp01(p.hover);
  double prs = std::clamp(p.press, -0.2, 1.2);

  Color baseCard = m3.m3surfaceContainerHigh;
  Color bg =
      Color::mix(m3.m3onSurface, baseCard, 0.07 * hov + 0.09 * std::max(0.0, prs));
  Color border = Color::mix(c.colPrimary, c.colOutlineVariant, 0.55 * hov);
  double corner = 16.0 - 4.0 * std::clamp(std::max(0.0, prs), 0.0, 1.0);
  double sc = 1.0 - 0.025 * prs + 0.008 * hov;

  cairo_save(cr);
  double cx = r.x + r.w * 0.5;
  double cy = r.y + r.h * 0.5;
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, sc, sc);
  cairo_translate(cr, -cx, -cy);

  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, bg.withAlpha(0.95 * a),
                  border.withAlpha((0.42 + 0.42 * hov) * a), 1.0);

  Color arrowCol = Color::mix(c.colPrimary, c.colSubtext, hov);
  if (p.singleCol) {
    double tx = r.x + 12.0;
    double tw = std::max(40.0, r.w - 42.0);
    double textY = r.y + std::max(8.0, (r.h - p.textHeight) * 0.5);
    drawText(cr, p.label, theme.fontMain, theme.fontSmaller,
             c.colOnLayer0.withAlpha(a), tx, textY, tw, r.h - 12.0,
             TextAlign::Left, false, 500, 3, true);
    if (!p.icon.empty()) {
      drawMaterialSymbol(cr, p.icon, 14.5, arrowCol.withAlpha(a),
                         r.x + r.w - 17.0, cy);
    }
  } else {
    double tx = r.x + 11.0;
    double ty = r.y + 9.0;
    double tw = std::max(40.0, r.w - 22.0);
    double thAvail = std::max(18.0, r.h - 32.0);
    drawText(cr, p.label, theme.fontMain, theme.fontSmaller,
             c.colOnLayer0.withAlpha(a), tx, ty, tw, thAvail, TextAlign::Left,
             false, 500, 4, true);
    if (!p.icon.empty()) {
      drawMaterialSymbol(cr, p.icon, 14.5, arrowCol.withAlpha(a), r.x + 18.0,
                         r.y + r.h - 14.0);
    }
  }
  cairo_restore(cr);
  return corner;
}

} // namespace lui

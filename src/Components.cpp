#include <logical-ui/Components.hpp>
#include <logical-ui/Draw.hpp>
#include <logical-ui/Widgets.hpp>

#include <algorithm>
#include <cmath>

namespace lui {

namespace {

constexpr double kPi = 3.14159265358979323846;

Color A(const Color &c, double a) { return c.withAlpha(c.a * a); }

double textWidth(const Theme &t, const std::string &s, double size,
                 int weight = 500) {
  if (s.empty())
    return 0.0;
  return measureTextWrapped(s, t.fontMain, size, 100000.0, weight).x;
}

double clampPress(double p) { return std::clamp(p, -0.25, 1.25); }
double pos(double v) { return std::max(0.0, v); }

// Rounded rect path with individual corner radii (tl, tr, br, bl).
void path4(cairo_t *cr, double x, double y, double w, double h, double tl,
           double tr, double br, double bl) {
  double m = std::min(w, h) * 0.5;
  tl = std::clamp(tl, 0.0, m);
  tr = std::clamp(tr, 0.0, m);
  br = std::clamp(br, 0.0, m);
  bl = std::clamp(bl, 0.0, m);
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - tr, y + tr, tr, -kPi / 2, 0);
  cairo_arc(cr, x + w - br, y + h - br, br, 0, kPi / 2);
  cairo_arc(cr, x + bl, y + h - bl, bl, kPi / 2, kPi);
  cairo_arc(cr, x + tl, y + tl, tl, kPi, 3 * kPi / 2);
  cairo_close_path(cr);
}

void fill4(cairo_t *cr, double x, double y, double w, double h, double tl,
           double tr, double br, double bl, const Color &c) {
  if (w <= 0.0 || h <= 0.0 || c.a <= 0.001)
    return;
  cairo_save(cr);
  cairo_new_path(cr);
  path4(cr, x, y, w, h, tl, tr, br, bl);
  setColor(cr, c);
  cairo_fill(cr);
  cairo_restore(cr);
}

void fillCircle(cairo_t *cr, double cx, double cy, double r, const Color &c) {
  if (r <= 0.0 || c.a <= 0.001)
    return;
  cairo_save(cr);
  cairo_new_path(cr);
  cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
  setColor(cr, c);
  cairo_fill(cr);
  cairo_restore(cr);
}

void strokeCircle(cairo_t *cr, double cx, double cy, double r, double lw,
                  const Color &c) {
  if (r <= 0.0 || c.a <= 0.001)
    return;
  cairo_save(cr);
  cairo_new_path(cr);
  cairo_arc(cr, cx, cy, r, 0, 2 * kPi);
  cairo_set_line_width(cr, lw);
  setColor(cr, c);
  cairo_stroke(cr);
  cairo_restore(cr);
}

void scaleAround(cairo_t *cr, double cx, double cy, double s) {
  cairo_translate(cr, cx, cy);
  cairo_scale(cr, s, s);
  cairo_translate(cr, -cx, -cy);
}

} // namespace

// ================================================================== schemes
MaterialColors darkScheme() { return MaterialColors{}; }

MaterialColors lightScheme() {
  MaterialColors m;
  auto h = [](const char *s) { return Color::fromHex(s); };
  m.darkmode = false;
  m.m3background = h("#fbf8ff");
  m.m3onBackground = h("#1b1b21");
  m.m3surface = h("#fbf8ff");
  m.m3surfaceBright = h("#fbf8ff");
  m.m3surfaceContainerLowest = h("#ffffff");
  m.m3surfaceContainerLow = h("#f5f2fa");
  m.m3surfaceContainer = h("#efedf4");
  m.m3surfaceContainerHigh = h("#e9e7ef");
  m.m3surfaceContainerHighest = h("#e3e1e9");
  m.m3onSurface = h("#1b1b21");
  m.m3onSurfaceVariant = h("#45464f");
  m.m3inverseSurface = h("#303036");
  m.m3inverseOnSurface = h("#f2eff7");
  m.m3outline = h("#767680");
  m.m3outlineVariant = h("#c6c5d0");
  m.m3shadow = h("#000000");
  m.m3primary = h("#505b92");
  m.m3onPrimary = h("#ffffff");
  m.m3primaryContainer = h("#dde1ff");
  m.m3onPrimaryContainer = h("#384379");
  m.m3secondary = h("#5a5d72");
  m.m3onSecondary = h("#ffffff");
  m.m3secondaryContainer = h("#dfe1f9");
  m.m3onSecondaryContainer = h("#424659");
  m.m3tertiary = h("#75546f");
  m.m3onTertiary = h("#ffffff");
  m.m3tertiaryContainer = h("#ffd7f3");
  m.m3onTertiaryContainer = h("#5c3c55");
  m.m3error = h("#ba1a1a");
  m.m3onError = h("#ffffff");
  m.m3errorContainer = h("#ffdad6");
  m.m3onErrorContainer = h("#93000a");
  return m;
}

Theme makeTheme(bool dark, const ThemeConfig &cfg) {
  Theme t;
  t.m3 = dark ? darkScheme() : lightScheme();
  t.recomputeColors(cfg);
  return t;
}

double stateLayerOpacity(double hover, double press) {
  return std::max(0.08 * Color::clamp01(hover), 0.10 * Color::clamp01(press));
}

// ================================================================== checkbox
void drawCheckbox(cairo_t *cr, const Theme &theme, const CheckboxProps &p) {
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha) * (p.enabled ? 1.0 : 0.38);
  if (a <= 0.003)
    return;
  double cx = p.rect.x + p.rect.w * 0.5, cy = p.rect.y + p.rect.h * 0.5;
  double t = Color::clamp01(p.indeterminate ? 1.0 : p.checkedT);
  Color accent = p.error ? m3.m3error : m3.m3primary;
  Color onAccent = p.error ? m3.m3onError : m3.m3onPrimary;
  Color idle = p.error ? m3.m3error : m3.m3onSurfaceVariant;

  double sl = p.enabled ? stateLayerOpacity(p.hover, p.press) : 0.0;
  if (sl > 0.002)
    fillCircle(cr, cx, cy, 20.0, A(t > 0.5 ? accent : m3.m3onSurface, sl * a));

  double s = 18.0 * (1.0 - 0.08 * pos(clampPress(p.press)));
  double x = cx - s * 0.5, y = cy - s * 0.5;
  if (t < 0.999)
    drawRoundedRect(cr, x + 1, y + 1, s - 2, s - 2, 2.0, Color{0, 0, 0, 0},
                    A(idle, (1.0 - t) * a), 2.0);
  if (t > 0.001) {
    drawRoundedRect(cr, x, y, s, s, 2.0, A(accent, t * a));
    cairo_save(cr);
    cairo_set_line_width(cr, 2.0);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    setColor(cr, onAccent, a);
    double k = s / 18.0;
    if (p.indeterminate) {
      cairo_move_to(cr, x + 5 * k, cy);
      cairo_line_to(cr, x + 13 * k, cy);
    } else {
      // progressive check stroke
      double p0x = x + 4.5 * k, p0y = y + 9.5 * k;
      double p1x = x + 7.5 * k, p1y = y + 12.5 * k;
      double p2x = x + 13.5 * k, p2y = y + 5.5 * k;
      double l1 = std::hypot(p1x - p0x, p1y - p0y);
      double l2 = std::hypot(p2x - p1x, p2y - p1y);
      double d = t * (l1 + l2);
      cairo_move_to(cr, p0x, p0y);
      if (d <= l1) {
        double f = d / l1;
        cairo_line_to(cr, p0x + (p1x - p0x) * f, p0y + (p1y - p0y) * f);
      } else {
        double f = (d - l1) / l2;
        cairo_line_to(cr, p1x, p1y);
        cairo_line_to(cr, p1x + (p2x - p1x) * f, p1y + (p2y - p1y) * f);
      }
    }
    cairo_stroke(cr);
    cairo_restore(cr);
  }
}

// ================================================================== radio
void drawRadio(cairo_t *cr, const Theme &theme, const RadioProps &p) {
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha) * (p.enabled ? 1.0 : 0.38);
  if (a <= 0.003)
    return;
  double cx = p.rect.x + p.rect.w * 0.5, cy = p.rect.y + p.rect.h * 0.5;
  double t = Color::clamp01(p.selectedT);
  double sl = p.enabled ? stateLayerOpacity(p.hover, p.press) : 0.0;
  if (sl > 0.002)
    fillCircle(cr, cx, cy, 20.0,
               A(t > 0.5 ? m3.m3primary : m3.m3onSurface, sl * a));
  Color ring = Color::mix(m3.m3primary, m3.m3onSurfaceVariant, t);
  strokeCircle(cr, cx, cy, 9.0, 2.0, A(ring, a));
  double dotR = 5.0 * t * (1.0 - 0.15 * pos(clampPress(p.press)));
  fillCircle(cr, cx, cy, dotR, A(m3.m3primary, a));
}

// ================================================================== slider
double sliderValueAt(const Rect &r, double px, int steps) {
  if (r.w <= 0.0)
    return 0.0;
  double v = Color::clamp01((px - r.x) / r.w);
  if (steps > 0)
    v = std::round(v * steps) / steps;
  return v;
}

void drawSlider(cairo_t *cr, const Theme &theme, const SliderProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha) * (p.enabled ? 1.0 : 0.38);
  if (r.w <= 0.0 || a <= 0.003)
    return;
  double v = Color::clamp01(p.value);
  double cy = r.y + r.h * 0.5;
  double trackH = 16.0, gap = 6.0;
  double prs = Color::clamp01(p.press);
  double hw = 4.0 - 2.0 * prs;
  double hx = r.x + v * r.w;
  double ty = cy - trackH * 0.5;

  double aEnd = hx - hw * 0.5 - gap;
  if (aEnd - r.x > 0.5)
    fill4(cr, r.x, ty, aEnd - r.x, trackH, 8, 2, 2, 8, A(m3.m3primary, a));
  double iStart = hx + hw * 0.5 + gap;
  double iEnd = r.x + r.w;
  if (iEnd - iStart > 0.5)
    fill4(cr, iStart, ty, iEnd - iStart, trackH, 2, 8, 8, 2,
          A(m3.m3secondaryContainer, a));

  if (p.steps > 0) {
    for (int i = 0; i <= p.steps; ++i) {
      double tx = r.x + r.w * i / p.steps;
      tx = std::clamp(tx, r.x + 6.0, r.x + r.w - 6.0);
      if (std::abs(tx - hx) < hw * 0.5 + gap + 2)
        continue;
      Color c = tx < hx ? m3.m3onPrimary : m3.m3onSecondaryContainer;
      fillCircle(cr, tx, cy, 2.0, A(c, a));
    }
  } else if (iEnd - iStart > 8.0) {
    fillCircle(cr, iEnd - 6.0, cy, 2.0, A(m3.m3primary, a));
  }

  double hh = std::min(44.0, r.h);
  drawRoundedRect(cr, hx - hw * 0.5, cy - hh * 0.5, hw, hh, hw * 0.5,
                  A(m3.m3primary, a));

  if (p.showValueLabel && !p.valueLabel.empty()) {
    double bw = std::max(48.0, textWidth(theme, p.valueLabel, 14) + 24);
    double bh = 44.0;
    double by = cy - hh * 0.5 - 4.0 - bh;
    drawRoundedRect(cr, hx - bw * 0.5, by, bw, bh, bh * 0.5,
                    A(m3.m3inverseSurface, a));
    drawText(cr, p.valueLabel, theme.fontMain, 14,
             A(m3.m3inverseOnSurface, a), hx - bw * 0.5, by, bw, bh,
             TextAlign::Center, false, 500);
  }
}

// ================================================================== progress
void drawLinearProgress(cairo_t *cr, const Theme &theme,
                        const LinearProgressProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || r.h <= 0.0 || a <= 0.003)
    return;
  double cy = r.y + r.h * 0.5;
  double th = p.wavy ? 4.0 : r.h;
  double gap = 4.0;

  auto drawActive = [&](double x0, double x1) {
    if (x1 - x0 < 0.5)
      return;
    if (!p.wavy) {
      drawRoundedRect(cr, x0, cy - th * 0.5, x1 - x0, th, th * 0.5,
                      A(m3.m3primary, a));
      return;
    }
    double amp = std::max(0.0, r.h * 0.5 - th * 0.5);
    double wl = 32.0;
    double phase = static_cast<double>(p.nowMs % 100000) * 0.006;
    cairo_save(cr);
    cairo_new_path(cr);
    for (double x = x0; x <= x1; x += 1.0) {
      double y = cy + amp * std::sin((x - r.x) / wl * 2 * kPi - phase);
      if (x == x0)
        cairo_move_to(cr, x, y);
      else
        cairo_line_to(cr, x, y);
    }
    cairo_set_line_width(cr, th);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    setColor(cr, m3.m3primary, a);
    cairo_stroke(cr);
    cairo_restore(cr);
  };
  auto drawTrack = [&](double x0, double x1) {
    if (x1 - x0 < 0.5)
      return;
    drawRoundedRect(cr, x0, cy - th * 0.5, x1 - x0, th, th * 0.5,
                    A(m3.m3secondaryContainer, a));
  };

  if (!p.indeterminate) {
    double ax = r.x + r.w * Color::clamp01(p.value);
    drawActive(r.x + (p.wavy ? th * 0.5 : 0.0), ax);
    drawTrack(std::max(r.x, ax + gap), r.x + r.w);
    fillCircle(cr, r.x + r.w - th * 0.5, cy, th * 0.5, A(m3.m3primary, a));
    return;
  }
  double t = static_cast<double>(p.nowMs % 1800) / 1800.0;
  auto seg = [&](double off) {
    double u = std::fmod(t + off, 1.0);
    double head = evalEasing(EasingType::InOutSine, std::min(1.0, u * 1.4));
    double tail = evalEasing(EasingType::InOutSine,
                             std::clamp((u - 0.25) * 1.4, 0.0, 1.0));
    return std::pair<double, double>{r.x + r.w * tail, r.x + r.w * head};
  };
  auto s1 = seg(0.0), s2 = seg(0.5);
  drawTrack(r.x, r.x + r.w);
  drawActive(s1.first, s1.second);
  drawActive(s2.first, s2.second);
}

void drawCircularProgress(cairo_t *cr, const Theme &theme,
                          const CircularProgressProps &p) {
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  if (p.radius <= 0.0 || a <= 0.003)
    return;
  cairo_save(cr);
  cairo_set_line_width(cr, p.thickness);
  cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
  if (!p.indeterminate) {
    double v = Color::clamp01(p.value);
    double start = -kPi / 2;
    double sweep = 2 * kPi * v;
    double gapA = (p.thickness + 4.0) / p.radius;
    if (v < 0.999) {
      cairo_new_path(cr);
      double s0 = start + sweep + gapA, s1 = start + 2 * kPi - gapA;
      if (s1 > s0) {
        cairo_arc(cr, p.cx, p.cy, p.radius, s0, s1);
        setColor(cr, m3.m3secondaryContainer, a);
        cairo_stroke(cr);
      }
    }
    if (v > 0.001) {
      cairo_new_path(cr);
      cairo_arc(cr, p.cx, p.cy, p.radius, start, start + sweep);
      setColor(cr, m3.m3primary, a);
      cairo_stroke(cr);
    }
  } else {
    double ms = static_cast<double>(p.nowMs % 1000000);
    double rot = ms * 0.0048;
    double sweep = (0.12 + 0.62 * (0.5 + 0.5 * std::sin(ms * 0.0035))) * 2 * kPi;
    cairo_new_path(cr);
    cairo_arc(cr, p.cx, p.cy, p.radius, rot, rot + sweep);
    setColor(cr, m3.m3primary, a);
    cairo_stroke(cr);
  }
  cairo_restore(cr);
}

// ================================================================== FAB
Vec2 fabSize(const Theme &theme, FabSize size, const std::string &label) {
  switch (size) {
  case FabSize::Small:
    return {40, 40};
  case FabSize::Regular:
    return {56, 56};
  case FabSize::Large:
    return {96, 96};
  case FabSize::Extended:
    if (label.empty())
      return {56, 56};
    return {16 + 24 + 12 + textWidth(theme, label, 15.5) + 20, 56};
  }
  return {56, 56};
}

double drawFab(cairo_t *cr, const Theme &theme, const FabProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  double corner = p.size == FabSize::Small   ? 12.0
                  : p.size == FabSize::Large ? 28.0
                                             : 16.0;
  if (r.w <= 0.0 || r.h <= 0.0 || a <= 0.003)
    return corner;
  Color bg, fg;
  switch (p.color) {
  case FabColor::PrimaryContainer:
    bg = m3.m3primaryContainer, fg = m3.m3onPrimaryContainer;
    break;
  case FabColor::SecondaryContainer:
    bg = m3.m3secondaryContainer, fg = m3.m3onSecondaryContainer;
    break;
  case FabColor::TertiaryContainer:
    bg = m3.m3tertiaryContainer, fg = m3.m3onTertiaryContainer;
    break;
  case FabColor::Surface:
    bg = m3.m3surfaceContainerHigh, fg = m3.m3primary;
    break;
  case FabColor::Primary:
    bg = m3.m3primary, fg = m3.m3onPrimary;
    break;
  }
  double hov = Color::clamp01(p.hover), prs = clampPress(p.press);
  double c = corner * (1.0 - 0.25 * Color::clamp01(prs));
  cairo_save(cr);
  scaleAround(cr, r.x + r.w * 0.5, r.y + r.h * 0.5, 1.0 - 0.04 * prs);
  double spread = (p.lowered ? 4.0 : 9.0) + 4.0 * hov;
  drawSoftShadow(cr, r.x, r.y, r.w, r.h, c, theme.colors.colShadow.withAlpha(
                                                theme.colors.colShadow.a * a),
                 spread, 2.0 + 2.0 * hov);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, c, A(bg, a));
  double sl = stateLayerOpacity(hov, prs);
  if (sl > 0.002)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, c, A(fg, sl * a));
  double isz = p.size == FabSize::Large ? 36.0 : 24.0;
  if (p.size == FabSize::Extended && !p.label.empty()) {
    double ix = r.x + 16 + 12;
    if (!p.icon.empty())
      drawMaterialSymbol(cr, p.icon, isz, A(fg, a), ix, r.y + r.h * 0.5);
    double tx = p.icon.empty() ? r.x + 20 : r.x + 16 + 24 + 12;
    drawText(cr, p.label, theme.fontMain, 15.5, A(fg, a), tx, r.y,
             r.x + r.w - tx - 8, r.h, TextAlign::Left, false, 500);
  } else {
    drawMaterialSymbol(cr, p.icon, isz, A(fg, a), r.x + r.w * 0.5,
                       r.y + r.h * 0.5);
  }
  cairo_restore(cr);
  return c;
}

// ================================================================== icon button
double drawStyledIconButton(cairo_t *cr, const Theme &theme,
                            const StyledIconButtonProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  double base = std::min(r.w, r.h) * 0.5;
  if (r.w <= 0.0 || a <= 0.003)
    return base;
  bool sel = p.toggleable && p.selected;
  bool unsel = p.toggleable && !p.selected;
  Color bg{0, 0, 0, 0}, fg = m3.m3onSurfaceVariant, border{0, 0, 0, 0};
  switch (p.style) {
  case IconButtonStyle::Standard:
    fg = sel ? m3.m3primary : m3.m3onSurfaceVariant;
    break;
  case IconButtonStyle::Filled:
    bg = unsel ? m3.m3surfaceContainerHighest : m3.m3primary;
    fg = unsel ? m3.m3primary : m3.m3onPrimary;
    break;
  case IconButtonStyle::Tonal:
    bg = unsel ? m3.m3surfaceContainerHighest : m3.m3secondaryContainer;
    fg = unsel ? m3.m3onSurfaceVariant : m3.m3onSecondaryContainer;
    break;
  case IconButtonStyle::Outlined:
    if (sel) {
      bg = m3.m3inverseSurface;
      fg = m3.m3inverseOnSurface;
    } else {
      border = m3.m3outlineVariant;
      fg = m3.m3onSurfaceVariant;
    }
    break;
  }
  if (!p.enabled) {
    if (bg.a > 0.0)
      bg = m3.m3onSurface.withAlpha(0.12);
    fg = m3.m3onSurface.withAlpha(0.38);
    border = border.a > 0 ? m3.m3onSurface.withAlpha(0.12) : border;
  }
  double prs = p.enabled ? clampPress(p.press) : 0.0;
  double hov = p.enabled ? Color::clamp01(p.hover) : 0.0;
  double target = sel ? base * 0.6 : base;
  double corner = target + (base * 0.45 - target) * Color::clamp01(prs);
  cairo_save(cr);
  scaleAround(cr, r.x + r.w * 0.5, r.y + r.h * 0.5, 1.0 - 0.06 * prs);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, A(bg, a), A(border, a),
                  border.a > 0 ? 1.0 : 0.0);
  double sl = stateLayerOpacity(hov, prs);
  if (sl > 0.002)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, A(fg, sl * a));
  drawMaterialSymbol(cr, p.icon, p.iconSize, A(fg, a), r.x + r.w * 0.5,
                     r.y + r.h * 0.5, sel || (p.style == IconButtonStyle::Filled && !unsel));
  cairo_restore(cr);
  return corner;
}

// ================================================================== segmented button
std::vector<Rect> computeSegmentedButtonRects(const Rect &r, size_t n) {
  std::vector<Rect> out;
  if (n == 0)
    return out;
  double w = r.w / static_cast<double>(n);
  for (size_t i = 0; i < n; ++i)
    out.push_back({r.x + w * i, r.y, w, r.h});
  return out;
}

void drawSegmentedButton(cairo_t *cr, const Theme &theme,
                         const SegmentedButtonProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || p.options.empty() || a <= 0.003)
    return;
  auto rects = computeSegmentedButtonRects(r, p.options.size());
  cairo_save(cr);
  cairo_new_path(cr);
  roundedRectPath(cr, r.x, r.y, r.w, r.h, r.h * 0.5);
  cairo_clip(cr);
  for (size_t i = 0; i < rects.size(); ++i) {
    const auto &o = p.options[i];
    const Rect &s = rects[i];
    if (o.selected)
      drawRoundedRect(cr, s.x, s.y, s.w, s.h, 0, A(m3.m3secondaryContainer, a));
    double sl = stateLayerOpacity(o.hover, o.press);
    Color fg = o.selected ? m3.m3onSecondaryContainer : m3.m3onSurface;
    if (sl > 0.002)
      drawRoundedRect(cr, s.x, s.y, s.w, s.h, 0, A(fg, sl * a));
    std::string icon = (o.selected && p.showCheck) ? "check" : o.icon;
    double tw = textWidth(theme, o.label, 14);
    double iw = icon.empty() ? 0.0 : 18.0 + (o.label.empty() ? 0.0 : 8.0);
    double sx = s.x + (s.w - tw - iw) * 0.5;
    if (!icon.empty())
      drawMaterialSymbol(cr, icon, 18, A(fg, a), sx + 9, s.y + s.h * 0.5);
    if (!o.label.empty())
      drawText(cr, o.label, theme.fontMain, 14, A(fg, a), sx + iw, s.y,
               tw + 4, s.h, TextAlign::Left, false, 500);
    if (i > 0)
      drawRoundedRect(cr, s.x - 0.5, s.y, 1.0, s.h, 0, A(m3.m3outline, a));
  }
  cairo_restore(cr);
  drawRoundedRect(cr, r.x + 0.5, r.y + 0.5, r.w - 1, r.h - 1, (r.h - 1) * 0.5,
                  Color{0, 0, 0, 0}, A(m3.m3outline, a), 1.0);
}

// ================================================================== chips
namespace {
bool chipHasIconSlot(const ChipProps &p) {
  return !p.icon.empty() || (p.kind == ChipKind::Filter && p.selected);
}
} // namespace

double measureChipWidth(const Theme &theme, const ChipProps &p) {
  double w = chipHasIconSlot(p) ? 8.0 + 18.0 + 8.0 : 16.0;
  w += textWidth(theme, p.label, 13.5);
  w += p.closable ? 8.0 + 18.0 + 8.0 : 16.0;
  return std::ceil(w);
}

Rect chipCloseRect(const ChipProps &p) {
  return {p.rect.x + p.rect.w - 34.0, p.rect.y, 34.0, p.rect.h};
}

double drawChip(cairo_t *cr, const Theme &theme, const ChipProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha) * (p.enabled ? 1.0 : 0.38);
  double corner = 8.0;
  if (r.w <= 0.0 || a <= 0.003)
    return corner;
  bool selected = p.selected && p.kind != ChipKind::Assist;
  Color bg{0, 0, 0, 0}, border = m3.m3outlineVariant;
  Color label = m3.m3onSurfaceVariant, icon = m3.m3primary;
  if (p.kind == ChipKind::Assist) {
    label = m3.m3onSurface;
  }
  if (p.kind == ChipKind::Suggestion)
    icon = m3.m3onSurfaceVariant;
  if (selected) {
    bg = m3.m3secondaryContainer;
    border = Color{0, 0, 0, 0};
    label = icon = m3.m3onSecondaryContainer;
  }
  if (p.elevated) {
    if (!selected)
      bg = m3.m3surfaceContainerLow;
    border = Color{0, 0, 0, 0};
    drawSoftShadow(cr, r.x, r.y, r.w, r.h, corner,
                   theme.colors.colShadow.withAlpha(theme.colors.colShadow.a * a * 0.8),
                   4.0, 1.0);
  }
  double prs = p.enabled ? clampPress(p.press) : 0.0;
  cairo_save(cr);
  scaleAround(cr, r.x + r.w * 0.5, r.y + r.h * 0.5, 1.0 - 0.03 * prs);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, A(bg, a), A(border, a),
                  border.a > 0 ? 1.0 : 0.0);
  double sl = p.enabled ? stateLayerOpacity(p.hover, prs) : 0.0;
  if (sl > 0.002)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, corner, A(label, sl * a));
  double x = r.x;
  if (chipHasIconSlot(p)) {
    std::string ic = (p.kind == ChipKind::Filter && p.selected) ? "check" : p.icon;
    drawMaterialSymbol(cr, ic, 18, A(icon, a), x + 8 + 9, r.y + r.h * 0.5);
    x += 8 + 18 + 8;
  } else {
    x += 16;
  }
  double right = r.x + r.w - (p.closable ? 34.0 : 16.0);
  drawText(cr, p.label, theme.fontMain, 13.5, A(label, a), x, r.y,
           std::max(1.0, right - x + 2), r.h, TextAlign::Left, false, 500);
  if (p.closable)
    drawMaterialSymbol(cr, "close", 18, A(label, a), r.x + r.w - 8 - 9,
                       r.y + r.h * 0.5);
  cairo_restore(cr);
  return corner;
}

std::vector<Rect> layoutFlow(const std::vector<double> &widths, double x,
                             double y, double maxWidth, double itemH,
                             double gapX, double gapY) {
  std::vector<Rect> out;
  double cx = x, cy = y;
  for (double w : widths) {
    if (cx > x && cx + w > x + maxWidth) {
      cx = x;
      cy += itemH + gapY;
    }
    out.push_back({cx, cy, w, itemH});
    cx += w + gapX;
  }
  return out;
}

// ================================================================== small elements
void drawBadge(cairo_t *cr, const Theme &theme, const BadgeProps &p) {
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  if (a <= 0.003)
    return;
  if (p.text.empty()) {
    fillCircle(cr, p.anchorX - 3.0, p.anchorY + 3.0, 3.0, A(m3.m3error, a));
    return;
  }
  double w = std::max(16.0, textWidth(theme, p.text, 11) + 8.0);
  double x = p.anchorX - 10.0, y = p.anchorY - 6.0;
  drawRoundedRect(cr, x, y, w, 16.0, 8.0, A(m3.m3error, a));
  drawText(cr, p.text, theme.fontMain, 11, A(m3.m3onError, a), x, y, w, 16.0,
           TextAlign::Center, false, 500);
}

void drawDivider(cairo_t *cr, const Theme &theme, double x, double y,
                 double length, bool vertical, double alpha) {
  Color c = A(theme.m3.m3outlineVariant, Color::clamp01(alpha));
  if (vertical)
    drawRoundedRect(cr, std::round(x), y, 1.0, length, 0, c);
  else
    drawRoundedRect(cr, x, std::round(y), length, 1.0, 0, c);
}

void drawAvatar(cairo_t *cr, const Theme &theme, const AvatarProps &p) {
  const auto &m3 = theme.m3;
  double a = Color::clamp01(p.alpha);
  if (p.size <= 0.0 || a <= 0.003)
    return;
  double x = p.cx - p.size * 0.5, y = p.cy - p.size * 0.5;
  if (p.image) {
    drawSurfaceScaled(cr, p.image, x, y, p.size, p.size, p.size * 0.5, a);
    return;
  }
  Color bg = p.background.a > 0.0 ? p.background : m3.m3primaryContainer;
  fillCircle(cr, p.cx, p.cy, p.size * 0.5, A(bg, a));
  drawText(cr, p.initials, theme.fontMain, p.size * 0.4,
           A(m3.m3onPrimaryContainer, a), x, y, p.size, p.size,
           TextAlign::Center, false, 500);
}

Rect drawTooltip(cairo_t *cr, const Theme &theme, const TooltipProps &p) {
  const auto &m3 = theme.m3;
  double t = Color::clamp01(p.showAnim);
  double w = textWidth(theme, p.text, 12, 450) + 16.0;
  double h = 24.0;
  double x = p.anchor.x + (p.anchor.w - w) * 0.5;
  double y = p.above ? p.anchor.y - 4.0 - h : p.anchor.y + p.anchor.h + 4.0;
  Rect box{x, y, w, h};
  if (t <= 0.01 || p.text.empty())
    return box;
  cairo_save(cr);
  scaleAround(cr, x + w * 0.5, p.above ? y + h : y, 0.85 + 0.15 * t);
  drawRoundedRect(cr, x, y, w, h, 4.0, A(m3.m3inverseSurface, t));
  drawText(cr, p.text, theme.fontMain, 12, A(m3.m3inverseOnSurface, t), x, y,
           w, h, TextAlign::Center, false, 450);
  cairo_restore(cr);
  return box;
}

RichTooltipRects computeRichTooltip(const Theme &theme, const RichTooltipProps &p) {
  double inner = p.width - 32.0;
  double h = 12.0;
  if (!p.title.empty())
    h += 20.0 + 4.0;
  if (!p.text.empty())
    h += measureTextWrapped(p.text, theme.fontMain, 13.5, inner, 450).y;
  RichTooltipRects out;
  if (!p.action.empty()) {
    h += 8.0;
    double aw = textWidth(theme, p.action, 14) + 24.0;
    out.action = {0, h, aw, 36.0};
    h += 36.0 + 8.0;
  } else {
    h += 12.0;
  }
  double x = p.anchor.x + (p.anchor.w - p.width) * 0.5;
  double y = p.above ? p.anchor.y - 6.0 - h : p.anchor.y + p.anchor.h + 6.0;
  out.box = {x, y, p.width, h};
  if (!p.action.empty())
    out.action = {x + 4.0, y + out.action.y, out.action.w, out.action.h};
  return out;
}

void drawRichTooltip(cairo_t *cr, const Theme &theme, const RichTooltipProps &p) {
  const auto &m3 = theme.m3;
  double t = Color::clamp01(p.showAnim);
  if (t <= 0.01)
    return;
  auto rr = computeRichTooltip(theme, p);
  const Rect &b = rr.box;
  cairo_save(cr);
  scaleAround(cr, b.x + b.w * 0.5, p.above ? b.y + b.h : b.y, 0.9 + 0.1 * t);
  drawSoftShadow(cr, b.x, b.y, b.w, b.h, 12.0,
                 theme.colors.colShadow.withAlpha(theme.colors.colShadow.a * t),
                 8.0, 2.0);
  drawRoundedRect(cr, b.x, b.y, b.w, b.h, 12.0, A(m3.m3surfaceContainer, t));
  double y = b.y + 12.0;
  if (!p.title.empty()) {
    drawText(cr, p.title, theme.fontMain, 14, A(m3.m3onSurfaceVariant, t),
             b.x + 16, y, b.w - 32, 20, TextAlign::Left, false, 500);
    y += 24.0;
  }
  if (!p.text.empty()) {
    y += drawMarkupText(cr, escapePangoMarkup(p.text), theme.fontMain, 13.5,
                        A(m3.m3onSurfaceVariant, t), b.x + 16, y, b.w - 32, 450);
  }
  if (!p.action.empty()) {
    const Rect &ar = rr.action;
    double sl = stateLayerOpacity(p.actionHover, p.actionPress);
    if (sl > 0.002)
      drawRoundedRect(cr, ar.x, ar.y, ar.w, ar.h, ar.h * 0.5,
                      A(m3.m3primary, sl * t));
    drawText(cr, p.action, theme.fontMain, 14, A(m3.m3primary, t), ar.x, ar.y,
             ar.w, ar.h, TextAlign::Center, false, 500);
  }
  cairo_restore(cr);
}

// ================================================================== containers
double drawM3Card(cairo_t *cr, const Theme &theme, const M3CardProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || r.h <= 0.0 || a <= 0.003)
    return p.cornerRadius;
  double hov = p.interactive ? Color::clamp01(p.hover) : 0.0;
  double prs = p.interactive ? clampPress(p.press) : 0.0;
  cairo_save(cr);
  scaleAround(cr, r.x + r.w * 0.5, r.y + r.h * 0.5, 1.0 - 0.012 * prs);
  Color bg = m3.m3surfaceContainerHighest, border{0, 0, 0, 0};
  if (p.style == CardStyle::Elevated) {
    bg = m3.m3surfaceContainerLow;
    drawSoftShadow(cr, r.x, r.y, r.w, r.h, p.cornerRadius,
                   theme.colors.colShadow.withAlpha(theme.colors.colShadow.a * a),
                   5.0 + 4.0 * hov, 1.0 + 2.0 * hov);
  } else if (p.style == CardStyle::Outlined) {
    bg = m3.m3surface;
    border = m3.m3outlineVariant;
  }
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, p.cornerRadius, A(bg, a),
                  A(border, a), border.a > 0 ? 1.0 : 0.0);
  double sl = stateLayerOpacity(hov, prs);
  if (sl > 0.002)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, p.cornerRadius,
                    A(m3.m3onSurface, sl * a));
  cairo_restore(cr);
  return p.cornerRadius;
}

void drawScrim(cairo_t *cr, const Theme &theme, const Rect &v, double alpha) {
  double a = Color::clamp01(alpha);
  if (a <= 0.003)
    return;
  drawRoundedRect(cr, v.x, v.y, v.w, v.h, 0, A(theme.m3.m3shadow, 0.32 * a));
}

namespace {
struct DialogMetrics {
  double headlineH = 0, suppH = 0, total = 0;
};
DialogMetrics dialogMetrics(const Theme &theme, const DialogProps &p, double w) {
  DialogMetrics m;
  double inner = w - 48.0;
  m.headlineH = p.headline.empty()
                    ? 0.0
                    : measureTextWrapped(p.headline, theme.fontMain, 22, inner, 400).y;
  m.suppH = p.supportingText.empty()
                ? 0.0
                : measureTextWrapped(p.supportingText, theme.fontMain, 14, inner, 400).y;
  double h = 24.0;
  if (!p.icon.empty())
    h += 24.0 + 16.0;
  h += m.headlineH;
  if (!p.supportingText.empty())
    h += (m.headlineH > 0 ? 16.0 : 0.0) + m.suppH;
  if (!p.buttons.empty())
    h += 24.0 + 40.0;
  h += 24.0;
  m.total = h;
  return m;
}
} // namespace

Rect computeDialogRect(const Theme &theme, const DialogProps &p, double vw,
                       double vh, double width) {
  width = std::clamp(width, 280.0, std::max(280.0, vw - 48.0));
  auto m = dialogMetrics(theme, p, width);
  return {std::round((vw - width) * 0.5), std::round((vh - m.total) * 0.5),
          width, m.total};
}

std::vector<Rect> computeDialogButtonRects(const Theme &theme, const DialogProps &p) {
  std::vector<Rect> out(p.buttons.size());
  double right = p.rect.x + p.rect.w - 24.0;
  double y = p.rect.y + p.rect.h - 24.0 - 40.0;
  for (size_t k = p.buttons.size(); k-- > 0;) {
    double w = textWidth(theme, p.buttons[k], 14) + 24.0;
    out[k] = {right - w, y, w, 40.0};
    right -= w + 8.0;
  }
  return out;
}

void drawDialog(cairo_t *cr, const Theme &theme, const DialogProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double t = Color::clamp01(p.showAnim);
  if (r.w <= 0.0 || t <= 0.01)
    return;
  auto m = dialogMetrics(theme, p, r.w);
  cairo_save(cr);
  scaleAround(cr, r.x + r.w * 0.5, r.y + r.h * 0.5, 0.92 + 0.08 * t);
  drawSoftShadow(cr, r.x, r.y, r.w, r.h, 28.0,
                 theme.colors.colShadow.withAlpha(theme.colors.colShadow.a * t),
                 12.0, 4.0);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, 28.0, A(m3.m3surfaceContainerHigh, t));
  double y = r.y + 24.0;
  bool centered = !p.icon.empty();
  if (centered) {
    drawMaterialSymbol(cr, p.icon, 24, A(m3.m3secondary, t), r.x + r.w * 0.5,
                       y + 12.0);
    y += 24.0 + 16.0;
  }
  if (!p.headline.empty()) {
    drawText(cr, p.headline, theme.fontMain, 22, A(m3.m3onSurface, t),
             r.x + 24, y, r.w - 48, m.headlineH,
             centered ? TextAlign::Center : TextAlign::Left, false, 400, 3, true);
    y += m.headlineH;
  }
  if (!p.supportingText.empty()) {
    if (m.headlineH > 0)
      y += 16.0;
    drawMarkupText(cr, escapePangoMarkup(p.supportingText), theme.fontMain, 14,
                   A(m3.m3onSurfaceVariant, t), r.x + 24, y, r.w - 48, 400);
  }
  auto br = computeDialogButtonRects(theme, p);
  for (size_t i = 0; i < br.size(); ++i) {
    double hv = i < p.buttonHover.size() ? p.buttonHover[i] : 0.0;
    double pr = i < p.buttonPress.size() ? p.buttonPress[i] : 0.0;
    double sl = stateLayerOpacity(hv, pr);
    if (sl > 0.002)
      drawRoundedRect(cr, br[i].x, br[i].y, br[i].w, br[i].h, 20.0,
                      A(m3.m3primary, sl * t));
    drawText(cr, p.buttons[i], theme.fontMain, 14, A(m3.m3primary, t),
             br[i].x, br[i].y, br[i].w, br[i].h, TextAlign::Center, false, 500);
  }
  cairo_restore(cr);
}

Rect drawBottomSheet(cairo_t *cr, const Theme &theme, const BottomSheetProps &p) {
  const auto &m3 = theme.m3;
  double t = std::clamp(p.showAnim, 0.0, 1.2);
  Rect r = p.rect;
  r.y += (1.0 - t) * r.h;
  if (r.w <= 0.0 || t <= 0.001)
    return r;
  double a = Color::clamp01(t * 3.0);
  drawSoftShadow(cr, r.x, r.y, r.w, r.h + 40, 28.0,
                 theme.colors.colShadow.withAlpha(theme.colors.colShadow.a * a),
                 10.0, -2.0);
  fill4(cr, r.x, r.y, r.w, r.h + 40.0, 28, 28, 0, 0,
        A(m3.m3surfaceContainerLow, a));
  if (p.dragHandle)
    drawRoundedRect(cr, r.x + r.w * 0.5 - 16.0, r.y + 22.0 - 2.0, 32.0, 4.0,
                    2.0, A(m3.m3onSurfaceVariant, 0.4 * a));
  return r;
}

// ================================================================== list item
double listItemHeight(const ListItemProps &p) {
  if (!p.overline.empty() && !p.supporting.empty())
    return 88.0;
  if (!p.overline.empty() || !p.supporting.empty())
    return 72.0;
  return 56.0;
}

void drawListItem(cairo_t *cr, const Theme &theme, const ListItemProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || r.h <= 0.0 || a <= 0.003)
    return;
  if (p.selected)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, 0, A(m3.m3secondaryContainer, a));
  double sl = stateLayerOpacity(p.hover, p.press);
  if (sl > 0.002)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, 0, A(m3.m3onSurface, sl * a));
  double cy = r.y + r.h * 0.5;
  double x = r.x + 16.0;
  double topAlignedY = (r.h >= 88.0) ? r.y + 12.0 + 20.0 : cy; // 3-line: top align

  auto control = [&](bool isCheckbox, double ccx, double ccy) {
    Rect cr40{ccx - 20.0, ccy - 20.0, 40.0, 40.0};
    if (isCheckbox)
      drawCheckbox(cr, theme, {.rect = cr40, .checkedT = p.controlT, .alpha = a});
    else
      drawRadio(cr, theme, {.rect = cr40, .selectedT = p.controlT, .alpha = a});
  };

  switch (p.leading) {
  case ListLeading::None:
    break;
  case ListLeading::Icon:
    drawMaterialSymbol(cr, p.leadingIcon, 24, A(m3.m3onSurfaceVariant, a),
                       x + 12, topAlignedY);
    x += 24 + 16;
    break;
  case ListLeading::Avatar:
    drawAvatar(cr, theme, {.cx = x + 20, .cy = topAlignedY, .size = 40,
                           .initials = p.avatarInitials, .alpha = a});
    x += 40 + 16;
    break;
  case ListLeading::Checkbox:
  case ListLeading::Radio:
    control(p.leading == ListLeading::Checkbox, x + 12, topAlignedY);
    x += 24 + 16;
    break;
  }

  double right = r.x + r.w - 16.0;
  switch (p.trailing) {
  case ListTrailing::None:
    break;
  case ListTrailing::Icon:
    drawMaterialSymbol(cr, p.trailingIcon, 24, A(m3.m3onSurfaceVariant, a),
                       right - 12, topAlignedY);
    right -= 24 + 16;
    break;
  case ListTrailing::Text: {
    double tw = textWidth(theme, p.trailingText, 11.5, 500);
    drawText(cr, p.trailingText, theme.fontMain, 11.5,
             A(m3.m3onSurfaceVariant, a), right - tw - 2, topAlignedY - 10,
             tw + 4, 20, TextAlign::Right, false, 500);
    right -= tw + 16;
    break;
  }
  case ListTrailing::Switch:
    drawSwitch(cr, theme, {{right - 52, topAlignedY - 16, 52, 32}, p.controlT,
                           p.controlT, 0.0, a});
    right -= 52 + 16;
    break;
  case ListTrailing::Checkbox:
  case ListTrailing::Radio:
    control(p.trailing == ListTrailing::Checkbox, right - 12, topAlignedY);
    right -= 24 + 16;
    break;
  }

  double w = std::max(1.0, right - x);
  double ovH = p.overline.empty() ? 0.0 : 16.0;
  double hdH = 24.0;
  double spLines = (r.h >= 88.0 && p.overline.empty()) ? 2.0 : 1.0;
  double spH = p.supporting.empty() ? 0.0 : 20.0 * spLines;
  double total = ovH + hdH + spH;
  double y = (r.h >= 88.0) ? r.y + 12.0 : cy - total * 0.5;
  if (ovH > 0) {
    drawText(cr, p.overline, theme.fontMain, 11.5, A(m3.m3onSurfaceVariant, a),
             x, y, w, ovH, TextAlign::Left, false, 500);
    y += ovH;
  }
  drawText(cr, p.headline, theme.fontMain, 16, A(m3.m3onSurface, a), x, y, w,
           hdH, TextAlign::Left, false, 400);
  y += hdH;
  if (spH > 0)
    drawText(cr, p.supporting, theme.fontMain, 14, A(m3.m3onSurfaceVariant, a),
             x, y, w, spLines > 1 ? 0.0 : spH, TextAlign::Left, false, 400,
             static_cast<int>(spLines), spLines > 1);
  if (p.divider)
    drawDivider(cr, theme, r.x + 16, r.y + r.h - 1, r.w - 32, false, a);
}

// ================================================================== top app bar
double topAppBarHeight(AppBarKind k) {
  switch (k) {
  case AppBarKind::Medium:
    return 112.0;
  case AppBarKind::Large:
    return 152.0;
  default:
    return 64.0;
  }
}

TopAppBarRects computeTopAppBarRects(const Rect &r, bool hasNav, size_t n) {
  TopAppBarRects out;
  if (hasNav)
    out.nav = {r.x + 4.0, r.y + 8.0, 48.0, 48.0};
  for (size_t i = 0; i < n; ++i) {
    // actions[0] is the leftmost of the action group
    double x = r.x + r.w - 4.0 - 48.0 * static_cast<double>(n - i);
    out.actions.push_back({x, r.y + 8.0, 48.0, 48.0});
  }
  return out;
}

void drawTopAppBar(cairo_t *cr, const Theme &theme, const TopAppBarProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || a <= 0.003)
    return;
  double st = Color::clamp01(p.scrolledT);
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, 0,
                  A(Color::mix(m3.m3surfaceContainer, m3.m3surface, st), a));
  auto rects = computeTopAppBarRects(r, !p.navIcon.empty(), p.actions.size());
  auto iconBtn = [&](const Rect &b, const std::string &icon, double hv,
                     double pr, const Color &c) {
    double sl = stateLayerOpacity(hv, pr);
    if (sl > 0.002)
      fillCircle(cr, b.x + 24, b.y + 24, 20, A(c, sl * a));
    drawMaterialSymbol(cr, icon, 24, A(c, a), b.x + 24, b.y + 24);
  };
  if (!p.navIcon.empty())
    iconBtn(rects.nav, p.navIcon, p.navHover, p.navPress, m3.m3onSurface);
  for (size_t i = 0; i < p.actions.size(); ++i)
    iconBtn(rects.actions[i], p.actions[i].icon, p.actions[i].hover,
            p.actions[i].press, m3.m3onSurfaceVariant);

  double left = r.x + (p.navIcon.empty() ? 16.0 : 56.0);
  double rightEdge = r.x + r.w - 4.0 - 48.0 * p.actions.size() - 8.0;
  bool big = p.kind == AppBarKind::Medium || p.kind == AppBarKind::Large;
  double topTitleA = big ? Color::clamp01((st - 0.5) * 2.0) : 1.0;
  if (topTitleA > 0.01) {
    bool center = p.kind == AppBarKind::CenterAligned;
    double tx = center ? r.x + 64.0 : left;
    double tw = center ? r.w - 128.0 : rightEdge - left;
    drawText(cr, p.title, theme.fontMain, 21, A(m3.m3onSurface, a * topTitleA),
             tx, r.y, tw, 64.0, center ? TextAlign::Center : TextAlign::Left,
             false, 400);
  }
  if (big) {
    double fs = p.kind == AppBarKind::Large ? 32.0 : 24.0;
    double bottomPad = p.kind == AppBarKind::Large ? 28.0 : 20.0;
    double lh = fs * 1.3;
    drawText(cr, p.title, theme.fontMain, fs, A(m3.m3onSurface, a * (1.0 - st)),
             r.x + 16, r.y + r.h - bottomPad - lh, r.w - 32, lh,
             TextAlign::Left, false, 400);
  }
}

// ================================================================== tabs
std::vector<Rect> computeTabRects(const Rect &r, size_t n) {
  return computeSegmentedButtonRects(r, n);
}

void drawTabs(cairo_t *cr, const Theme &theme, const TabsProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || p.items.empty() || a <= 0.003)
    return;
  auto rects = computeTabRects(r, p.items.size());
  std::vector<double> contentW(p.items.size());
  for (size_t i = 0; i < p.items.size(); ++i) {
    const auto &it = p.items[i];
    const Rect &s = rects[i];
    bool sel = i == p.selectedIndex;
    Color fg = sel ? (p.secondary ? m3.m3onSurface : m3.m3primary)
                   : m3.m3onSurfaceVariant;
    double sl = stateLayerOpacity(it.hover, it.press);
    if (sl > 0.002)
      drawRoundedRect(cr, s.x, s.y, s.w, s.h, 0, A(m3.m3onSurface, sl * a));
    double tw = textWidth(theme, it.label, 14);
    contentW[i] = std::max(tw, it.icon.empty() ? 0.0 : 24.0);
    if (!it.icon.empty() && !it.label.empty()) {
      drawMaterialSymbol(cr, it.icon, 24, A(fg, a), s.x + s.w * 0.5,
                         s.y + s.h * 0.5 - 10, sel);
      drawText(cr, it.label, theme.fontMain, 14, A(fg, a), s.x, s.y + s.h * 0.5 + 4,
               s.w, 20, TextAlign::Center, false, 500);
    } else if (!it.icon.empty()) {
      drawMaterialSymbol(cr, it.icon, 24, A(fg, a), s.x + s.w * 0.5,
                         s.y + s.h * 0.5, sel);
    } else {
      drawText(cr, it.label, theme.fontMain, 14, A(fg, a), s.x, s.y, s.w, s.h,
               TextAlign::Center, false, 500);
    }
  }
  drawDivider(cr, theme, r.x, r.y + r.h - 1, r.w, false, a);
  double ip = std::clamp(p.indicatorPos, 0.0, static_cast<double>(p.items.size() - 1));
  size_t i0 = static_cast<size_t>(std::floor(ip));
  size_t i1 = std::min(i0 + 1, p.items.size() - 1);
  double f = ip - static_cast<double>(i0);
  auto lerp = [&](double u, double v) { return u + (v - u) * f; };
  if (p.secondary) {
    double x = lerp(rects[i0].x, rects[i1].x);
    drawRoundedRect(cr, x, r.y + r.h - 2, rects[0].w, 2, 0, A(m3.m3primary, a));
  } else {
    double w = lerp(contentW[i0], contentW[i1]);
    double cx = lerp(rects[i0].x + rects[i0].w * 0.5, rects[i1].x + rects[i1].w * 0.5);
    w = std::max(24.0, w);
    fill4(cr, cx - w * 0.5, r.y + r.h - 3, w, 3, 3, 3, 0, 0, A(m3.m3primary, a));
  }
}

// ================================================================== navigation bar
std::vector<Rect> computeNavigationBarRects(const Rect &r, size_t n) {
  return computeSegmentedButtonRects(r, n);
}

void drawNavigationBar(cairo_t *cr, const Theme &theme, const NavigationBarProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || a <= 0.003)
    return;
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, 0, A(m3.m3surfaceContainer, a));
  auto rects = computeNavigationBarRects(r, p.items.size());
  for (size_t i = 0; i < p.items.size(); ++i) {
    const auto &it = p.items[i];
    const Rect &s = rects[i];
    bool sel = i == p.selectedIndex;
    double cx = s.x + s.w * 0.5, icy = r.y + 12.0 + 16.0;
    if (sel) {
      double t = std::clamp(p.indicatorT, 0.0, 1.1);
      double w = 32.0 + 32.0 * t;
      drawRoundedRect(cr, cx - w * 0.5, icy - 16, w, 32, 16,
                      A(m3.m3secondaryContainer, a * Color::clamp01(t * 2)));
    }
    double sl = stateLayerOpacity(it.hover, it.press);
    if (sl > 0.002)
      drawRoundedRect(cr, cx - 32, icy - 16, 64, 32, 16, A(m3.m3onSurface, sl * a));
    Color ic = sel ? m3.m3onSecondaryContainer : m3.m3onSurfaceVariant;
    drawMaterialSymbol(cr, it.icon, 24, A(ic, a), cx, icy, sel);
    if (!it.badge.empty())
      drawBadge(cr, theme, {.anchorX = cx + 12, .anchorY = icy - 12,
                            .text = it.badge == "!" ? "" : it.badge, .alpha = a});
    drawText(cr, it.label, theme.fontMain, 12,
             A(sel ? m3.m3onSurface : m3.m3onSurfaceVariant, a), s.x, r.y + 48,
             s.w, 20, TextAlign::Center, false, sel ? 600 : 500);
  }
}

// ================================================================== search bar
Rect searchBarTrailingRect(const Rect &r) {
  return {r.x + r.w - 52.0, r.y + (r.h - 48.0) * 0.5, 48.0, 48.0};
}

void drawSearchBar(cairo_t *cr, const Theme &theme, const SearchBarProps &p) {
  const auto &m3 = theme.m3;
  const Rect &r = p.rect;
  double a = Color::clamp01(p.alpha);
  if (r.w <= 0.0 || a <= 0.003)
    return;
  Color bg = p.focused ? m3.m3surfaceContainerHighest : m3.m3surfaceContainerHigh;
  drawRoundedRect(cr, r.x, r.y, r.w, r.h, r.h * 0.5, A(bg, a));
  double sl = stateLayerOpacity(p.hover, p.press);
  if (sl > 0.002)
    drawRoundedRect(cr, r.x, r.y, r.w, r.h, r.h * 0.5, A(m3.m3onSurface, sl * a));
  double cy = r.y + r.h * 0.5;
  double x = r.x + 16.0;
  if (!p.leadingIcon.empty()) {
    drawMaterialSymbol(cr, p.leadingIcon, 24, A(m3.m3onSurface, a), x + 12, cy);
    x += 24 + 16;
  } else {
    x += 4;
  }
  double right = r.x + r.w - (p.trailingIcon.empty() ? 20.0 : 56.0);
  bool empty = p.text.empty();
  drawText(cr, empty ? p.placeholder : p.text, theme.fontMain, 16,
           A(empty ? m3.m3onSurfaceVariant : m3.m3onSurface, a), x, r.y,
           std::max(1.0, right - x), r.h, TextAlign::Left, false, 400);
  if (p.caretAlpha > 0.01) {
    double tw = empty ? 0.0 : textWidth(theme, p.text, 16, 400);
    double cxp = std::min(x + tw + 1.0, right);
    drawRoundedRect(cr, cxp, cy - 11, 2, 22, 1, A(m3.m3primary, a * p.caretAlpha));
  }
  if (!p.trailingIcon.empty()) {
    Rect t = searchBarTrailingRect(r);
    drawMaterialSymbol(cr, p.trailingIcon, 24, A(m3.m3onSurfaceVariant, a),
                       t.x + 24, t.y + 24);
  }
}

} // namespace lui

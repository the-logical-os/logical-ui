#include <logical-ui/Draw.hpp>
#include <logical-ui/LatexMath.hpp>

#include "Internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <unordered_map>

namespace lui {

namespace {

struct SymbolMask {
  cairo_surface_t *surf = nullptr;
  double offsetX = 0.0;
  double offsetY = 0.0;
};

std::unordered_map<std::string, PangoFontDescription *> gFontDescCache;
std::unordered_map<std::string, SymbolMask> gSymbolMaskCache;
PangoContext *gTextPangoCtx = nullptr;
PangoLayout *gTextPangoLayout = nullptr;
PangoContext *gIconPangoCtx = nullptr;
PangoLayout *gIconPangoLayout = nullptr;

cairo_font_options_t *getTextFontOptions() {
  static cairo_font_options_t *fo = []() {
    auto *o = cairo_font_options_create();
    cairo_font_options_set_antialias(o, CAIRO_ANTIALIAS_GRAY);
    cairo_font_options_set_hint_metrics(o, CAIRO_HINT_METRICS_OFF);
    cairo_font_options_set_hint_style(o, CAIRO_HINT_STYLE_SLIGHT);
    return o;
  }();
  return fo;
}

cairo_font_options_t *getIconFontOptions() {
  static cairo_font_options_t *fo = []() {
    auto *o = cairo_font_options_create();
    cairo_font_options_set_antialias(o, CAIRO_ANTIALIAS_GRAY);
    cairo_font_options_set_hint_metrics(o, CAIRO_HINT_METRICS_OFF);
    cairo_font_options_set_hint_style(o, CAIRO_HINT_STYLE_NONE);
    return o;
  }();
  return fo;
}

void renderInlineMathShape(cairo_t *cr, PangoAttrShape *attr, gboolean doPath,
                           gpointer) {
  if (doPath || !attr || !attr->data)
    return;
  const auto *sp =
      static_cast<const std::shared_ptr<MathLayout> *>(attr->data);
  if (!sp || !*sp)
    return;

  double bx = 0.0, by = 0.0;
  cairo_get_current_point(cr, &bx, &by);

  Color col{1.0, 1.0, 1.0, 1.0};
  cairo_pattern_t *src = cairo_get_source(cr);
  if (src && cairo_pattern_get_type(src) == CAIRO_PATTERN_TYPE_SOLID) {
    cairo_pattern_get_rgba(src, &col.r, &col.g, &col.b, &col.a);
  }
  cairo_save(cr);
  drawMathLayout(cr, **sp, bx + 1.5, by, col);
  cairo_restore(cr);
}

gpointer copyMathShapeData(gconstpointer data) {
  const auto *sp = static_cast<const std::shared_ptr<MathLayout> *>(data);
  return new std::shared_ptr<MathLayout>(*sp);
}

void destroyMathShapeData(gpointer data) {
  delete static_cast<std::shared_ptr<MathLayout> *>(data);
}

PangoFontDescription *getCachedIconFontDesc(int sizePx, bool filled) {
  char keyBuf[64];
  std::snprintf(keyBuf, sizeof(keyBuf), "__mat#%d#%d", sizePx, filled ? 1 : 0);
  std::string key(keyBuf);

  if (auto it = gFontDescCache.find(key); it != gFontDescCache.end()) {
    return it->second;
  }

  PangoFontDescription *desc = pango_font_description_new();
  pango_font_description_set_family(desc, "Material Symbols Rounded");
  pango_font_description_set_absolute_size(desc,
                                           std::max(1, sizePx) * PANGO_SCALE);
  pango_font_description_set_variations(
      desc, filled ? "FILL=1,wght=600,opsz=24" : "FILL=0,wght=400,opsz=24");
  gFontDescCache[key] = desc;
  return desc;
}

enum class CharClass { Space, Newline, Word, Punct };

uint32_t decodeUtf8At(const std::string &s, size_t pos, size_t &nextPos) {
  size_t n = s.size();
  if (pos >= n) {
    nextPos = n;
    return 0;
  }
  unsigned char b0 = static_cast<unsigned char>(s[pos]);
  if (b0 < 0x80) {
    nextPos = pos + 1;
    return b0;
  }
  size_t seqLen = 1;
  uint32_t cp = b0;
  if ((b0 & 0xE0) == 0xC0 && b0 >= 0xC2) {
    seqLen = 2;
    cp = b0 & 0x1F;
  } else if ((b0 & 0xF0) == 0xE0) {
    seqLen = 3;
    cp = b0 & 0x0F;
  } else if ((b0 & 0xF8) == 0xF0 && b0 <= 0xF4) {
    seqLen = 4;
    cp = b0 & 0x07;
  }
  if (pos + seqLen <= n) {
    bool valid = true;
    for (size_t k = 1; k < seqLen; ++k) {
      unsigned char bk = static_cast<unsigned char>(s[pos + k]);
      if ((bk & 0xC0) != 0x80) {
        valid = false;
        break;
      }
      cp = (cp << 6) | (bk & 0x3F);
    }
    if (valid) {
      nextPos = pos + seqLen;
      return cp;
    }
  }
  nextPos = utf8NextChar(s, pos);
  return b0;
}

CharClass classifyCodepoint(uint32_t cp) {
  if (cp == '\n' || cp == '\r')
    return CharClass::Newline;
  if (cp == ' ' || cp == '\t' || cp == 0x00A0 || cp == 0x200B)
    return CharClass::Space;
  if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z') ||
      (cp >= '0' && cp <= '9') || cp == '_' ||
      (cp >= 0x00C0 && cp <= 0x02AF) || (cp >= 0x0370 && cp <= 0x03FF) ||
      (cp >= 0x0400 && cp <= 0x052F) || (cp >= 0x1E00 && cp <= 0x1EFF) ||
      (cp >= 0x3040 && cp <= 0x30FF) || (cp >= 0x4E00 && cp <= 0x9FFF) ||
      (cp >= 0xAC00 && cp <= 0xD7AF)) {
    return CharClass::Word;
  }
  return CharClass::Punct;
}

} // namespace

namespace detail {

PangoContext *sharedTextContext() {
  if (!gTextPangoCtx) {
    PangoFontMap *fm = pango_cairo_font_map_get_default();
    gTextPangoCtx = pango_font_map_create_context(fm);
    pango_cairo_context_set_font_options(gTextPangoCtx, getTextFontOptions());
    pango_cairo_context_set_shape_renderer(gTextPangoCtx, renderInlineMathShape,
                                           nullptr, nullptr);
  }
  return gTextPangoCtx;
}

PangoLayout *sharedTextLayout() {
  if (!gTextPangoLayout) {
    gTextPangoLayout = pango_layout_new(sharedTextContext());
  }
  return gTextPangoLayout;
}

PangoLayout *sharedIconLayout() {
  if (!gIconPangoLayout) {
    PangoFontMap *fm = pango_cairo_font_map_get_default();
    gIconPangoCtx = pango_font_map_create_context(fm);
    pango_cairo_context_set_font_options(gIconPangoCtx, getIconFontOptions());
    gIconPangoLayout = pango_layout_new(gIconPangoCtx);
  }
  return gIconPangoLayout;
}

void resetSharedLayout(PangoLayout *layout) {
  pango_layout_set_attributes(layout, nullptr);
  pango_layout_set_single_paragraph_mode(layout, FALSE);
  pango_layout_set_height(layout, -1);
  pango_layout_set_width(layout, -1);
  pango_layout_set_wrap(layout, PANGO_WRAP_WORD_CHAR);
  pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_NONE);
  pango_layout_set_alignment(layout, PANGO_ALIGN_LEFT);
  pango_layout_set_spacing(layout, 0);
}

PangoFontDescription *getCachedTextFontDesc(const std::string &family,
                                            double sizePx, int weight) {
  int halfPx = std::max(2, static_cast<int>(std::round(sizePx * 2.0)));
  int qWeight = (weight >= 650)   ? 700
                : (weight >= 550) ? 600
                : (weight >= 475) ? 500
                                  : 400;

  char keyBuf[192];
  std::snprintf(keyBuf, sizeof(keyBuf), "%s#%d#%d", family.c_str(), halfPx,
                qWeight);
  std::string key(keyBuf);

  if (auto it = gFontDescCache.find(key); it != gFontDescCache.end()) {
    return it->second;
  }
  if (gFontDescCache.size() >= 64) {
    for (auto &kv : gFontDescCache) {
      if (kv.second)
        pango_font_description_free(kv.second);
    }
    gFontDescCache.clear();
  }

  PangoFontDescription *desc = pango_font_description_new();
  pango_font_description_set_family(desc, family.c_str());
  pango_font_description_set_absolute_size(desc, (halfPx * 0.5) * PANGO_SCALE);
  pango_font_description_set_weight(desc, static_cast<PangoWeight>(qWeight));
  if (family.find("Mono") == std::string::npos &&
      family.find("mono") == std::string::npos) {
    pango_font_description_set_variations(desc, "wdth=100,opsz=18");
  }
  gFontDescCache[key] = desc;
  return desc;
}

void applyValidatedMarkup(PangoLayout *layout, const std::string &markup) {
  PangoAttrList *attrs = nullptr;
  char *plain = nullptr;
  GError *err = nullptr;
  if (pango_parse_markup(markup.c_str(), static_cast<int>(markup.size()), 0,
                         &attrs, &plain, nullptr, &err)) {
    pango_layout_set_text(layout, plain ? plain : "", -1);
    pango_layout_set_attributes(layout, attrs);
    if (plain)
      g_free(plain);
    if (attrs)
      pango_attr_list_unref(attrs);
  } else {
    if (err)
      g_error_free(err);
    pango_layout_set_attributes(layout, nullptr);
    pango_layout_set_text(layout, markup.c_str(),
                          static_cast<int>(markup.size()));
  }
}

void applyMarkupWithInlineMath(PangoLayout *layout, const std::string &markup,
                               const std::vector<std::string> &mathExprs,
                               double fontSize, double maxWidth) {
  if (mathExprs.empty()) {
    applyValidatedMarkup(layout, markup);
    return;
  }

  PangoAttrList *attrs = nullptr;
  char *plain = nullptr;
  GError *err = nullptr;
  if (!pango_parse_markup(markup.c_str(), static_cast<int>(markup.size()), 0,
                          &attrs, &plain, nullptr, &err)) {
    if (err)
      g_error_free(err);
    pango_layout_set_attributes(layout, nullptr);
    pango_layout_set_text(layout, markup.c_str(),
                          static_cast<int>(markup.size()));
    return;
  }

  std::string plainStr = plain ? plain : "";
  if (plain)
    g_free(plain);
  if (!attrs)
    attrs = pango_attr_list_new();

  static const std::string kObjRepl = "\xEF\xBF\xBC";
  size_t pos = 0;
  size_t mIdx = 0;
  while (mIdx < mathExprs.size() &&
         (pos = plainStr.find(kObjRepl, pos)) != std::string::npos) {
    auto ml = layoutLatexMath(mathExprs[mIdx], fontSize, false,
                              std::max(40.0, maxWidth - 8.0));
    int wP = static_cast<int>(std::ceil(ml->width + 3.0) * PANGO_SCALE);
    int ascP = static_cast<int>(std::ceil(ml->ascent) * PANGO_SCALE);
    int hP =
        static_cast<int>(std::ceil(ml->ascent + ml->descent) * PANGO_SCALE);
    PangoRectangle ink{0, -ascP, wP, hP};
    PangoRectangle logical{0, -ascP, wP, hP};
    auto *data = new std::shared_ptr<MathLayout>(std::move(ml));
    PangoAttribute *attr = pango_attr_shape_new_with_data(
        &ink, &logical, data, copyMathShapeData, destroyMathShapeData);
    attr->start_index = static_cast<guint>(pos);
    attr->end_index = static_cast<guint>(pos + kObjRepl.size());
    pango_attr_list_insert(attrs, attr);
    pos += kObjRepl.size();
    ++mIdx;
  }

  pango_layout_set_text(layout, plainStr.c_str(),
                        static_cast<int>(plainStr.size()));
  pango_layout_set_attributes(layout, attrs);
  pango_attr_list_unref(attrs);
}

std::string colorToHex(const Color &c) {
  auto b = [](double v) -> int {
    return std::clamp(static_cast<int>(std::round(v * 255.0)), 0, 255);
  };
  char buf[16];
  std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", b(c.r), b(c.g), b(c.b));
  return std::string(buf);
}

} // namespace detail

std::string sanitizeUtf8(const std::string &in) {
  std::string out;
  out.reserve(in.size());
  size_t i = 0;
  size_t n = in.size();
  while (i < n) {
    unsigned char b = static_cast<unsigned char>(in[i]);
    if (b < 0x80) {
      if (b >= 0x20 || b == '\n' || b == '\r' || b == '\t')
        out.push_back(static_cast<char>(b));
      ++i;
      continue;
    }
    size_t seqLen = 0;
    if ((b & 0xE0) == 0xC0 && b >= 0xC2)
      seqLen = 2;
    else if ((b & 0xF0) == 0xE0)
      seqLen = 3;
    else if ((b & 0xF8) == 0xF0 && b <= 0xF4)
      seqLen = 4;
    else {
      ++i;
      continue;
    }
    if (i + seqLen > n)
      break;
    bool valid = true;
    for (size_t k = 1; k < seqLen; ++k) {
      if ((static_cast<unsigned char>(in[i + k]) & 0xC0) != 0x80) {
        valid = false;
        break;
      }
    }
    if (valid) {
      out.append(in, i, seqLen);
      i += seqLen;
    } else {
      ++i;
    }
  }
  return out;
}

size_t utf8SnapBack(const std::string &s, size_t pos) {
  if (pos >= s.size())
    return s.size();
  while (pos > 0 && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80)
    --pos;
  return pos;
}

size_t utf8PrevChar(const std::string &s, size_t pos) {
  pos = utf8SnapBack(s, pos);
  if (pos == 0)
    return 0;
  --pos;
  while (pos > 0 && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80)
    --pos;
  return pos;
}

size_t utf8NextChar(const std::string &s, size_t pos) {
  pos = utf8SnapBack(s, pos);
  if (pos >= s.size())
    return s.size();
  ++pos;
  while (pos < s.size() &&
         (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80)
    ++pos;
  return pos;
}

size_t utf8PrevWord(const std::string &s, size_t pos) {
  pos = utf8SnapBack(s, pos);
  if (pos == 0)
    return 0;

  bool skippedSpace = false;
  while (pos > 0) {
    size_t prev = utf8PrevChar(s, pos);
    size_t dummy = 0;
    CharClass cls = classifyCodepoint(decodeUtf8At(s, prev, dummy));
    if (cls == CharClass::Space) {
      pos = prev;
      skippedSpace = true;
    } else {
      break;
    }
  }
  if (pos == 0)
    return 0;

  size_t firstPrev = utf8PrevChar(s, pos);
  size_t dummy = 0;
  CharClass targetCls = classifyCodepoint(decodeUtf8At(s, firstPrev, dummy));
  if (targetCls == CharClass::Newline) {
    if (!skippedSpace) {
      pos = firstPrev;
      if (pos > 0 && s[pos] == '\n' && s[pos - 1] == '\r')
        --pos;
    }
    return pos;
  }

  pos = firstPrev;
  while (pos > 0) {
    size_t prev = utf8PrevChar(s, pos);
    if (classifyCodepoint(decodeUtf8At(s, prev, dummy)) == targetCls)
      pos = prev;
    else
      break;
  }
  return pos;
}

size_t utf8NextWord(const std::string &s, size_t pos) {
  pos = utf8SnapBack(s, pos);
  size_t n = s.size();
  if (pos >= n)
    return n;

  size_t nextPos = pos;
  CharClass firstCls = classifyCodepoint(decodeUtf8At(s, pos, nextPos));
  if (firstCls == CharClass::Newline) {
    if (s[pos] == '\r' && nextPos < n && s[nextPos] == '\n')
      return nextPos + 1;
    return nextPos;
  }

  bool skippedSpace = false;
  while (pos < n) {
    size_t nx = pos;
    CharClass cls = classifyCodepoint(decodeUtf8At(s, pos, nx));
    if (cls == CharClass::Space) {
      pos = nx;
      skippedSpace = true;
    } else {
      break;
    }
  }
  if (pos >= n)
    return n;

  CharClass targetCls = classifyCodepoint(decodeUtf8At(s, pos, nextPos));
  if (targetCls == CharClass::Newline) {
    if (!skippedSpace)
      pos = nextPos;
    return pos;
  }

  pos = nextPos;
  while (pos < n) {
    size_t nx = pos;
    if (classifyCodepoint(decodeUtf8At(s, pos, nx)) == targetCls)
      pos = nx;
    else
      break;
  }
  return pos;
}

std::pair<size_t, size_t> utf8WordBoundsAt(const std::string &s, size_t pos) {
  if (s.empty())
    return {0, 0};
  pos = utf8SnapBack(s, pos);
  if (pos >= s.size())
    pos = utf8PrevChar(s, s.size());

  size_t nextPos = pos;
  CharClass cls = classifyCodepoint(decodeUtf8At(s, pos, nextPos));
  if (cls == CharClass::Newline)
    return {pos, nextPos};

  size_t start = pos;
  size_t dummy = 0;
  while (start > 0) {
    size_t prev = utf8PrevChar(s, start);
    if (classifyCodepoint(decodeUtf8At(s, prev, dummy)) == cls)
      start = prev;
    else
      break;
  }
  size_t end = nextPos;
  while (end < s.size()) {
    size_t nx = end;
    if (classifyCodepoint(decodeUtf8At(s, end, nx)) == cls)
      end = nx;
    else
      break;
  }
  return {start, end};
}

void setColor(cairo_t *cr, const Color &c, double extraAlpha) {
  cairo_set_source_rgba(cr, c.r, c.g, c.b,
                        Color::clamp01(c.a * extraAlpha));
}

void roundedRectPath(cairo_t *cr, double x, double y, double w, double h,
                     double radius) {
  if (w <= 0.0 || h <= 0.0)
    return;
  double r = std::min({radius, w * 0.5, h * 0.5});
  if (r <= 0.1) {
    cairo_rectangle(cr, x, y, w, h);
    return;
  }
  constexpr double kPi = 3.14159265358979323846;
  cairo_new_sub_path(cr);
  cairo_arc(cr, x + w - r, y + r, r, -kPi * 0.5, 0.0);
  cairo_arc(cr, x + w - r, y + h - r, r, 0.0, kPi * 0.5);
  cairo_arc(cr, x + r, y + h - r, r, kPi * 0.5, kPi);
  cairo_arc(cr, x + r, y + r, r, kPi, kPi * 1.5);
  cairo_close_path(cr);
}

void drawRoundedRect(cairo_t *cr, double x, double y, double w, double h,
                     double radius, const Color &fill, const Color &border,
                     double borderWidth) {
  if (w <= 0.0 || h <= 0.0)
    return;
  if (fill.a > 0.001) {
    cairo_new_path(cr);
    roundedRectPath(cr, x, y, w, h, radius);
    setColor(cr, fill);
    cairo_fill(cr);
  }
  if (borderWidth > 0.0 && border.a > 0.001) {
    double inset = borderWidth * 0.5;
    cairo_new_path(cr);
    roundedRectPath(cr, x + inset, y + inset, w - borderWidth, h - borderWidth,
                    std::max(0.0, radius - inset));
    setColor(cr, border);
    cairo_set_line_width(cr, borderWidth);
    cairo_stroke(cr);
  }
}

void drawSoftShadow(cairo_t *cr, double x, double y, double w, double h,
                    double radius, const Color &baseShadowColor, double spread,
                    double offsetY) {
  if (baseShadowColor.a <= 0.001 || spread <= 0.0 || w <= 0.0 || h <= 0.0)
    return;
  const int steps = 5;
  for (int i = steps; i >= 1; --i) {
    double frac = static_cast<double>(i) / steps;
    double pad = spread * frac;
    double alpha =
        baseShadowColor.a * (1.0 - frac * 0.80) * (1.0 - frac * 0.45) * 0.22;
    cairo_new_path(cr);
    roundedRectPath(cr, x - pad * 0.72, y - pad * 0.35 + offsetY * frac,
                    w + pad * 1.44, h + pad * 1.18, radius + pad * 0.58);
    cairo_set_source_rgba(cr, baseShadowColor.r, baseShadowColor.g,
                          baseShadowColor.b, alpha);
    cairo_fill(cr);
  }
}

void drawTopSpecularRim(cairo_t *cr, double x, double y, double w, double h,
                        double radius, bool darkmode, double alpha) {
  if (w <= 4.0 || h <= 4.0 || alpha <= 0.005)
    return;
  cairo_save(cr);
  double inset = 0.75;
  roundedRectPath(cr, x + inset, y + inset, w - inset * 2.0, h - inset * 2.0,
                  std::max(0.0, radius - inset));
  cairo_pattern_t *pat = cairo_pattern_create_linear(0.0, y, 0.0, y + 48.0);
  double topA = (darkmode ? 0.11 : 0.38) * Color::clamp01(alpha);
  double midA = (darkmode ? 0.025 : 0.10) * Color::clamp01(alpha);
  cairo_pattern_add_color_stop_rgba(pat, 0.0, 1.0, 1.0, 1.0, topA);
  cairo_pattern_add_color_stop_rgba(pat, 0.45, 1.0, 1.0, 1.0, midA);
  cairo_pattern_add_color_stop_rgba(pat, 1.0, 1.0, 1.0, 1.0, 0.0);
  cairo_set_source(cr, pat);
  cairo_set_line_width(cr, 1.0);
  cairo_stroke(cr);
  cairo_pattern_destroy(pat);
  cairo_restore(cr);
}

void drawAuraBorder(cairo_t *cr, double x, double y, double w, double h,
                    double radius, double phaseRad, double intensity,
                    const Theme &theme) {
  double eff = Color::clamp01(intensity);
  if (w <= 4.0 || h <= 4.0 || eff <= 0.004)
    return;

  Color cBlue = Color::mix(Color::fromHex("#4285F4"), theme.m3.m3primary, 0.75);
  Color cIndigo =
      Color::mix(Color::fromHex("#7B61FF"), theme.m3.m3primary, 0.80);
  Color cViolet =
      Color::mix(Color::fromHex("#C58AF9"), theme.m3.m3tertiary, 0.78);
  Color cRose = Color::mix(theme.m3.m3tertiary, theme.m3.m3primary, 0.65);

  double cx = x + w * 0.5;
  double cy = y + h * 0.5;
  double reach = std::hypot(w * 0.5, h * 0.5);
  double dx = std::cos(phaseRad) * reach;
  double dy = std::sin(phaseRad) * reach;

  auto strokeWithAlpha = [&](double inset, double lineW, double aMul) {
    cairo_save(cr);
    cairo_pattern_t *pat =
        cairo_pattern_create_linear(cx - dx, cy - dy, cx + dx, cy + dy);
    double a = Color::clamp01(eff * aMul);
    cairo_pattern_add_color_stop_rgba(pat, 0.00, cBlue.r, cBlue.g, cBlue.b, a);
    cairo_pattern_add_color_stop_rgba(pat, 0.35, cIndigo.r, cIndigo.g, cIndigo.b,
                                      a);
    cairo_pattern_add_color_stop_rgba(pat, 0.70, cViolet.r, cViolet.g, cViolet.b,
                                      a);
    cairo_pattern_add_color_stop_rgba(pat, 1.00, cRose.r, cRose.g, cRose.b, a);
    roundedRectPath(cr, x + inset, y + inset, std::max(0.0, w - inset * 2.0),
                    std::max(0.0, h - inset * 2.0),
                    std::max(0.0, radius - inset));
    cairo_set_source(cr, pat);
    cairo_set_line_width(cr, lineW);
    cairo_stroke(cr);
    cairo_pattern_destroy(pat);
    cairo_restore(cr);
  };

  strokeWithAlpha(-0.5, 4.5, 0.18);
  strokeWithAlpha(0.8, 1.6, 0.78);
}

void drawExpressiveLoadingIndicator(cairo_t *cr, double cx, double cy,
                                    double radius, uint64_t nowMs,
                                    const Color &containerColor,
                                    const Color &shapeColor, double alpha) {
  double a = Color::clamp01(alpha);
  if (radius <= 1.0 || a <= 0.004)
    return;

  if (containerColor.a > 0.01) {
    cairo_save(cr);
    setColor(cr, containerColor, a);
    cairo_arc(cr, cx, cy, radius * 1.48, 0.0, 6.283185307179586);
    cairo_fill(cr);
    cairo_restore(cr);
  }

  constexpr double kTwoPi = 6.283185307179586;
  double cycle = std::fmod(static_cast<double>(nowMs) * 0.0011, 4.0);
  int idxA = static_cast<int>(std::floor(cycle)) % 4;
  int idxB = (idxA + 1) % 4;
  double frac = cycle - std::floor(cycle);
  double blend = 0.5 - 0.5 * std::cos(3.14159265358979323846 * frac);

  auto evalShape = [](int idx, double theta) -> double {
    switch (idx) {
    case 0:
      return 0.80 + 0.18 * std::cos(4.0 * theta);
    case 1: {
      double ca = std::pow(std::abs(std::cos(theta)), 3.4);
      double sa = std::pow(std::abs(std::sin(theta)), 3.4);
      double super = 1.0 / std::pow(std::max(1e-4, ca + sa), 1.0 / 3.4);
      return 0.78 * std::min(1.22, super);
    }
    case 2:
      return 0.84 + 0.14 * std::cos(7.0 * theta);
    default:
      return 0.81 + 0.17 * std::cos(5.0 * theta);
    }
  };

  double rot = static_cast<double>(nowMs) * 0.0026;
  double pulse = 0.96 + 0.04 * std::sin(static_cast<double>(nowMs) * 0.004);
  double rScale = radius * pulse;

  cairo_save(cr);
  cairo_new_path(cr);
  constexpr int kSteps = 64;
  for (int i = 0; i < kSteps; ++i) {
    double theta = (kTwoPi * i) / kSteps;
    double localAngle = theta - rot;
    double rNorm =
        (1.0 - blend) * evalShape(idxA, localAngle) +
        blend * evalShape(idxB, localAngle);
    double r = rScale * rNorm;
    double px = cx + r * std::cos(theta);
    double py = cy + r * std::sin(theta);
    if (i == 0)
      cairo_move_to(cr, px, py);
    else
      cairo_line_to(cr, px, py);
  }
  cairo_close_path(cr);
  setColor(cr, shapeColor, a);
  cairo_fill(cr);
  cairo_restore(cr);
}

void drawVerticalFadeEdge(cairo_t *cr, double x, double y, double w,
                          double fadeH, const Color &bgColor, bool isTop,
                          double alpha) {
  double a = Color::clamp01(bgColor.a * alpha);
  if (w <= 1.0 || fadeH <= 1.0 || a <= 0.004)
    return;
  cairo_save(cr);
  cairo_pattern_t *pat = cairo_pattern_create_linear(0.0, y, 0.0, y + fadeH);
  cairo_pattern_add_color_stop_rgba(pat, 0.0, bgColor.r, bgColor.g, bgColor.b,
                                    isTop ? a : 0.0);
  cairo_pattern_add_color_stop_rgba(pat, 1.0, bgColor.r, bgColor.g, bgColor.b,
                                    isTop ? 0.0 : a);
  cairo_rectangle(cr, x, y, w, fadeH);
  cairo_set_source(cr, pat);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  cairo_restore(cr);
}

void drawScrollbar(cairo_t *cr, double x, double trackTop, double trackHeight,
                   double scrollY, double maxScrollY, double viewportH,
                   const Color &thumbColor, double alpha, double width,
                   double minThumbH) {
  if (maxScrollY <= 4.0 || trackHeight <= 4.0 || viewportH <= 0.0 ||
      alpha <= 0.004) {
    return;
  }
  double thumbH = std::max(
      minThumbH, trackHeight * (viewportH / (viewportH + maxScrollY)));
  thumbH = std::min(thumbH, trackHeight);
  double frac = std::clamp(scrollY / maxScrollY, 0.0, 1.0);
  double thumbY = trackTop + frac * (trackHeight - thumbH);
  drawRoundedRect(cr, x, thumbY, width, thumbH, width * 0.5,
                  thumbColor.withAlpha(thumbColor.a * alpha));
}

double caretBlinkAlpha(uint64_t nowMs, uint64_t originMs) {
  uint64_t elapsed = (nowMs >= originMs) ? (nowMs - originMs) : 0;
  uint64_t phase = elapsed % 1060;
  if (phase >= 410 && phase < 530) {
    return 0.5 +
           0.5 * std::cos(3.14159265358979323846 * (phase - 410) / 120.0);
  }
  if (phase >= 530 && phase < 940) {
    return 0.0;
  }
  if (phase >= 940) {
    return 0.5 -
           0.5 * std::cos(3.14159265358979323846 * (phase - 940) / 120.0);
  }
  return 1.0;
}

Vec2 measureText(cairo_t *cr, const std::string &text,
                 const std::string &fontFamily, double fontSizePx, int weight) {
  (void)cr;
  PangoLayout *layout = detail::sharedTextLayout();
  detail::resetSharedLayout(layout);
  pango_layout_set_font_description(
      layout, detail::getCachedTextFontDesc(fontFamily, fontSizePx, weight));
  pango_layout_set_text(layout, text.c_str(), static_cast<int>(text.size()));
  int lw = 0, lh = 0;
  pango_layout_get_pixel_size(layout, &lw, &lh);
  return {static_cast<double>(lw), static_cast<double>(lh)};
}

Vec2 measureTextWrapped(const std::string &text, const std::string &fontFamily,
                        double fontSizePx, double maxWidth, int weight,
                        bool isMarkup) {
  PangoLayout *layout = detail::sharedTextLayout();
  detail::resetSharedLayout(layout);
  pango_layout_set_font_description(
      layout, detail::getCachedTextFontDesc(fontFamily, fontSizePx, weight));
  pango_layout_set_width(
      layout, static_cast<int>(std::max(10.0, maxWidth) * PANGO_SCALE));
  pango_layout_set_spacing(layout, static_cast<int>(3.0 * PANGO_SCALE));
  if (isMarkup) {
    detail::applyValidatedMarkup(layout, text);
  } else {
    pango_layout_set_text(layout, text.c_str(), static_cast<int>(text.size()));
  }
  int lw = 0, lh = 0;
  pango_layout_get_pixel_size(layout, &lw, &lh);
  return {static_cast<double>(lw), static_cast<double>(lh)};
}

void drawText(cairo_t *cr, const std::string &text,
              const std::string &fontFamily, double fontSizePx,
              const Color &color, double x, double y, double w, double h,
              TextAlign align, bool elideMiddle, int weight, int maxLines,
              bool wrap) {
  if (text.empty() || color.a <= 0.001)
    return;
  PangoLayout *layout = detail::sharedTextLayout();
  detail::resetSharedLayout(layout);
  pango_layout_set_font_description(
      layout, detail::getCachedTextFontDesc(fontFamily, fontSizePx, weight));
  if (w > 0.0) {
    pango_layout_set_width(layout, static_cast<int>(w * PANGO_SCALE));
    if (!wrap) {
      pango_layout_set_single_paragraph_mode(layout, TRUE);
      pango_layout_set_height(layout, 0);
      pango_layout_set_ellipsize(
          layout, elideMiddle ? PANGO_ELLIPSIZE_MIDDLE : PANGO_ELLIPSIZE_END);
    } else if (maxLines > 1) {
      pango_layout_set_height(layout, -maxLines);
      pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    }
  }

  PangoAlignment pa = PANGO_ALIGN_LEFT;
  if (align == TextAlign::Center)
    pa = PANGO_ALIGN_CENTER;
  else if (align == TextAlign::Right)
    pa = PANGO_ALIGN_RIGHT;
  pango_layout_set_alignment(layout, pa);

  pango_layout_set_text(layout, text.c_str(), static_cast<int>(text.size()));
  int lw = 0, lh = 0;
  pango_layout_get_pixel_size(layout, &lw, &lh);

  double drawY = y;
  if (h > 0.0 && !wrap) {
    drawY = y + (h - lh) * 0.5;
  }

  cairo_save(cr);
  setColor(cr, color);
  cairo_move_to(cr, x, drawY);
  pango_cairo_show_layout(cr, layout);
  cairo_restore(cr);
}

double drawMarkupText(cairo_t *cr, const std::string &markup,
                      const std::string &fontFamily, double fontSizePx,
                      const Color &color, double x, double y, double w,
                      int weight) {
  if (markup.empty() || color.a <= 0.001)
    return 0.0;
  PangoLayout *layout = detail::sharedTextLayout();
  detail::resetSharedLayout(layout);
  pango_layout_set_font_description(
      layout, detail::getCachedTextFontDesc(fontFamily, fontSizePx, weight));
  pango_layout_set_width(layout,
                         static_cast<int>(std::max(10.0, w) * PANGO_SCALE));
  pango_layout_set_spacing(layout, static_cast<int>(3.0 * PANGO_SCALE));
  detail::applyValidatedMarkup(layout, markup);

  int lw = 0, lh = 0;
  pango_layout_get_pixel_size(layout, &lw, &lh);

  cairo_save(cr);
  setColor(cr, color);
  cairo_move_to(cr, x, y);
  pango_cairo_show_layout(cr, layout);
  cairo_restore(cr);
  return static_cast<double>(lh);
}

void drawMaterialSymbol(cairo_t *cr, const std::string &symbolName,
                        double iconSizePx, const Color &color, double centerX,
                        double centerY, bool filled) {
  if (symbolName.empty() || color.a <= 0.001)
    return;
  int qSize = std::max(8, static_cast<int>(std::round(iconSizePx)));
  char keyBuf[96];
  std::snprintf(keyBuf, sizeof(keyBuf), "%s#%d#%d", symbolName.c_str(), qSize,
                filled ? 1 : 0);
  std::string key(keyBuf);

  auto it = gSymbolMaskCache.find(key);
  if (it == gSymbolMaskCache.end()) {
    if (gSymbolMaskCache.size() >= 128) {
      for (auto &kv : gSymbolMaskCache) {
        if (kv.second.surf)
          cairo_surface_destroy(kv.second.surf);
      }
      gSymbolMaskCache.clear();
    }

    PangoLayout *layout = detail::sharedIconLayout();
    pango_layout_set_font_description(layout,
                                      getCachedIconFontDesc(qSize, filled));
    pango_layout_set_text(layout, symbolName.c_str(),
                          static_cast<int>(symbolName.size()));

    PangoRectangle ink{}, logical{};
    pango_layout_get_pixel_extents(layout, &ink, &logical);
    int pad = 2;
    int sw = std::max(1, ink.width + pad * 2);
    int sh = std::max(1, ink.height + pad * 2);

    cairo_surface_t *mask = cairo_image_surface_create(CAIRO_FORMAT_A8, sw, sh);
    cairo_t *mcr = cairo_create(mask);
    cairo_set_source_rgba(mcr, 1, 1, 1, 1);
    cairo_move_to(mcr, pad - ink.x, pad - ink.y);
    pango_cairo_show_layout(mcr, layout);
    cairo_destroy(mcr);

    SymbolMask sm;
    sm.surf = mask;
    sm.offsetX = -sw * 0.5;
    sm.offsetY = -sh * 0.5;
    it = gSymbolMaskCache.emplace(key, sm).first;
  }

  const SymbolMask &sm = it->second;
  if (!sm.surf)
    return;
  cairo_save(cr);
  setColor(cr, color);
  cairo_mask_surface(cr, sm.surf, std::round(centerX + sm.offsetX),
                     std::round(centerY + sm.offsetY));
  cairo_restore(cr);
}

void drawSurfaceScaled(cairo_t *cr, cairo_surface_t *surf, double x, double y,
                       double w, double h, double radius, double alpha) {
  if (!surf || alpha <= 0.001 || w <= 0.0 || h <= 0.0)
    return;
  int sw = cairo_image_surface_get_width(surf);
  int sh = cairo_image_surface_get_height(surf);
  if (sw <= 0 || sh <= 0)
    return;

  cairo_save(cr);
  if (radius > 0.1) {
    roundedRectPath(cr, x, y, w, h, radius);
    cairo_clip(cr);
  }
  double sx = w / sw;
  double sy = h / sh;
  double scale = std::max(sx, sy);
  double dw = sw * scale;
  double dh = sh * scale;
  double ox = x + (w - dw) * 0.5;
  double oy = y + (h - dh) * 0.5;
  cairo_translate(cr, ox, oy);
  cairo_scale(cr, scale, scale);
  cairo_set_source_surface(cr, surf, 0, 0);
  cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_BILINEAR);
  cairo_paint_with_alpha(cr, alpha);
  cairo_restore(cr);
}

void drawRipple(cairo_t *cr, const Rect &r, double cornerRadius,
                const RippleState &rp, const Color &tint) {
  double op = rp.opacity.value();
  double rad = rp.radius.value();
  if (op <= 0.003 || rad <= 0.5 || r.w <= 0.0 || r.h <= 0.0)
    return;
  cairo_save(cr);
  roundedRectPath(cr, r.x, r.y, r.w, r.h, cornerRadius);
  cairo_clip(cr);
  double cx = r.x + rp.cx;
  double cy = r.y + rp.cy;
  cairo_pattern_t *pat = cairo_pattern_create_radial(cx, cy, 0.0, cx, cy, rad);
  cairo_pattern_add_color_stop_rgba(pat, 0.0, tint.r, tint.g, tint.b,
                                    Color::clamp01(op));
  cairo_pattern_add_color_stop_rgba(pat, 0.72, tint.r, tint.g, tint.b,
                                    Color::clamp01(op * 0.92));
  cairo_pattern_add_color_stop_rgba(pat, 1.0, tint.r, tint.g, tint.b, 0.0);
  cairo_set_source(cr, pat);
  cairo_arc(cr, cx, cy, rad, 0.0, 6.283185307179586);
  cairo_fill(cr);
  cairo_pattern_destroy(pat);
  cairo_restore(cr);
}

std::string escapePangoMarkup(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 16);
  for (char c : s) {
    switch (c) {
    case '&':
      out += "&amp;";
      break;
    case '<':
      out += "&lt;";
      break;
    case '>':
      out += "&gt;";
      break;
    default:
      out.push_back(c);
      break;
    }
  }
  return out;
}

void clearRenderCaches() {
  for (auto &kv : gSymbolMaskCache) {
    if (kv.second.surf)
      cairo_surface_destroy(kv.second.surf);
  }
  gSymbolMaskCache.clear();
  for (auto &kv : gFontDescCache) {
    if (kv.second)
      pango_font_description_free(kv.second);
  }
  gFontDescCache.clear();
  if (gTextPangoLayout) {
    g_object_unref(gTextPangoLayout);
    gTextPangoLayout = nullptr;
  }
  if (gTextPangoCtx) {
    g_object_unref(gTextPangoCtx);
    gTextPangoCtx = nullptr;
  }
  if (gIconPangoLayout) {
    g_object_unref(gIconPangoLayout);
    gIconPangoLayout = nullptr;
  }
  if (gIconPangoCtx) {
    g_object_unref(gIconPangoCtx);
    gIconPangoCtx = nullptr;
  }
  clearLatexMathCaches();
}

void RippleOverlay::trigger(const Rect &targetRect, double cornerRadius,
                            double pointerX, double pointerY, const Color &tint,
                            uint64_t nowMs) {
  rect_ = targetRect;
  cornerRadius_ = cornerRadius;
  tint_ = tint;
  state_.trigger(pointerX - targetRect.x, pointerY - targetRect.y,
                 std::hypot(targetRect.w, targetRect.h), nowMs);
}

void RippleOverlay::release(uint64_t nowMs) { state_.release(nowMs); }

bool RippleOverlay::update(uint64_t nowMs) { return state_.update(nowMs); }

bool RippleOverlay::running() const { return state_.running(); }

bool RippleOverlay::active() const {
  return rect_.w > 0.0 && rect_.h > 0.0 && state_.opacity.value() > 0.003;
}

void RippleOverlay::draw(cairo_t *cr) const {
  if (active())
    drawRipple(cr, rect_, cornerRadius_, state_, tint_);
}

void RippleOverlay::clear() {
  rect_ = Rect{};
  cornerRadius_ = 0.0;
  state_.radius.setImmediate(0.0);
  state_.opacity.setImmediate(0.0);
}

} // namespace lui

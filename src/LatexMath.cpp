#include <logical-ui/LatexMath.hpp>
#include <logical-ui/Draw.hpp>

#include <pango/pangocairo.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace lui {

// =========================================================================
// Dedicated PangoContext & Font Cache (isolated from gTextPangoCtx)
// =========================================================================

namespace {

PangoContext *gMathPangoCtx = nullptr;
std::unordered_map<std::string, PangoFontDescription *> gMathFontCache;

cairo_font_options_t *mathFontOptions() {
  static cairo_font_options_t *fo = []() {
    auto *o = cairo_font_options_create();
    cairo_font_options_set_antialias(o, CAIRO_ANTIALIAS_GRAY);
    cairo_font_options_set_hint_metrics(o, CAIRO_HINT_METRICS_OFF);
    cairo_font_options_set_hint_style(o, CAIRO_HINT_STYLE_SLIGHT);
    return o;
  }();
  return fo;
}

PangoContext *mathPangoContext() {
  if (!gMathPangoCtx) {
    PangoFontMap *fm = pango_cairo_font_map_get_default();
    gMathPangoCtx = pango_font_map_create_context(fm);
    pango_cairo_context_set_font_options(gMathPangoCtx, mathFontOptions());
  }
  return gMathPangoCtx;
}

bool hasStixMathFont() {
  static int cached = -1;
  if (cached >= 0)
    return cached != 0;
  cached = 0;
  PangoFontMap *fm = pango_cairo_font_map_get_default();
  PangoFontFamily **fams = nullptr;
  int nfams = 0;
  pango_font_map_list_families(fm, &fams, &nfams);
  for (int i = 0; i < nfams; ++i) {
    const char *name = pango_font_family_get_name(fams[i]);
    if (name && (std::strcmp(name, "STIX Two Math") == 0 ||
                 std::strcmp(name, "STIX Two Text") == 0)) {
      cached = 1;
      break;
    }
  }
  g_free(fams);
  return cached != 0;
}

const char *mathSerifFamily() {
  return hasStixMathFont() ? "STIX Two Math, STIX Two Text, Noto Serif"
                           : "Noto Serif, Liberation Serif, serif";
}

const char *mathSansFamily() { return "Google Sans Flex, Noto Sans, sans"; }
const char *mathMonoFamily() { return "Noto Sans Mono, monospace"; }

PangoFontDescription *getMathFontDesc(const char *family, double sizePx,
                                      bool italic, bool bold) {
  int halfPx = std::max(4, static_cast<int>(std::round(sizePx * 2.0)));
  char keyBuf[160];
  std::snprintf(keyBuf, sizeof(keyBuf), "%s#%d#%d#%d", family, halfPx,
                italic ? 1 : 0, bold ? 1 : 0);
  std::string key(keyBuf);
  if (auto it = gMathFontCache.find(key); it != gMathFontCache.end())
    return it->second;
  if (gMathFontCache.size() >= 128) {
    for (auto &kv : gMathFontCache) {
      if (kv.second)
        pango_font_description_free(kv.second);
    }
    gMathFontCache.clear();
  }
  PangoFontDescription *desc = pango_font_description_new();
  pango_font_description_set_family(desc, family);
  pango_font_description_set_absolute_size(desc, (halfPx * 0.5) * PANGO_SCALE);
  pango_font_description_set_style(
      desc, italic ? PANGO_STYLE_ITALIC : PANGO_STYLE_NORMAL);
  pango_font_description_set_weight(
      desc, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
  gMathFontCache[key] = desc;
  return desc;
}

} // namespace

// =========================================================================
// Render Operations inside MathLayout::Impl
// =========================================================================

struct PathCmd {
  enum Kind { MoveTo, LineTo, CurveTo, Close };
  Kind kind = MoveTo;
  double x1 = 0.0, y1 = 0.0;
  double x2 = 0.0, y2 = 0.0;
  double x3 = 0.0, y3 = 0.0;
};

struct TextOp {
  PangoLayout *layout = nullptr;
  double x = 0.0;
  double y = 0.0; // top-left Y relative to baseline 0
};

struct RuleOp {
  double x = 0.0;
  double y = 0.0;
  double w = 0.0;
  double h = 0.0;
};

struct PathOp {
  std::vector<PathCmd> cmds;
  bool stroke = true;
  double lineWidth = 1.2;
  bool roundCap = true;
};

struct MathLayout::Impl {
  std::vector<TextOp> texts;
  std::vector<RuleOp> rules;
  std::vector<PathOp> paths;

  ~Impl() {
    for (auto &t : texts) {
      if (t.layout) {
        g_object_unref(t.layout);
        t.layout = nullptr;
      }
    }
  }
};

// =========================================================================
// TeX Symbols, Lexer, and AST
// =========================================================================

namespace {

enum class MathClass { Ord, Op, Bin, Rel, Open, Close, Punct };
enum class FontStyle { MathItalic, Roman, Bold, BoldItalic, Sans, Mono, Text };

enum class AccentKind {
  Vec,
  RightArrow,
  Hat,
  WideHat,
  Bar,
  Overline,
  Underline,
  Tilde,
  WideTilde,
  Dot,
  DDot,
  OverBrace,
  UnderBrace
};

struct Token {
  enum Kind { Cmd, LBrace, RBrace, Caret, Underscore, Amp, Prime, Char, Eof };
  Kind kind = Eof;
  std::string text;
  size_t pos = 0; // byte offset in input for raw scans
};

size_t utf8CharBytes(const std::string &s, size_t i) {
  if (i >= s.size())
    return 0;
  unsigned char b = static_cast<unsigned char>(s[i]);
  size_t len = 1;
  if ((b & 0x80) == 0)
    len = 1;
  else if ((b & 0xE0) == 0xC0)
    len = 2;
  else if ((b & 0xF0) == 0xE0)
    len = 3;
  else if ((b & 0xF8) == 0xF0)
    len = 4;
  return std::min(len, s.size() - i);
}

std::vector<Token> tokenizeTeX(const std::string &src) {
  std::vector<Token> out;
  out.reserve(src.size() / 2 + 8);
  size_t i = 0;
  size_t n = src.size();
  while (i < n) {
    char c = src[i];
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      ++i;
      continue;
    }
    if (c == '%') {
      while (i < n && src[i] != '\n')
        ++i;
      continue;
    }
    if (c == '\\') {
      size_t start = i++;
      if (i >= n)
        break;
      char nx = src[i];
      if (std::isalpha(static_cast<unsigned char>(nx))) {
        size_t cs = i;
        while (i < n && std::isalpha(static_cast<unsigned char>(src[i])))
          ++i;
        // Optional single '*' suffix on environment/command names
        if (i < n && src[i] == '*')
          ++i;
        out.push_back({Token::Cmd, src.substr(cs, i - cs), start});
      } else {
        size_t clen = utf8CharBytes(src, i);
        out.push_back({Token::Cmd, src.substr(i, clen), start});
        i += clen;
      }
      continue;
    }
    if (c == '{') {
      out.push_back({Token::LBrace, "{", i++});
      continue;
    }
    if (c == '}') {
      out.push_back({Token::RBrace, "}", i++});
      continue;
    }
    if (c == '^') {
      out.push_back({Token::Caret, "^", i++});
      continue;
    }
    if (c == '_') {
      out.push_back({Token::Underscore, "_", i++});
      continue;
    }
    if (c == '&') {
      out.push_back({Token::Amp, "&", i++});
      continue;
    }
    if (c == '\'') {
      out.push_back({Token::Prime, "'", i++});
      continue;
    }
    size_t clen = utf8CharBytes(src, i);
    out.push_back({Token::Char, src.substr(i, clen), i});
    i += clen;
  }
  out.push_back({Token::Eof, "", n});
  return out;
}

struct AstNode {
  enum Kind {
    Row,
    Atom,
    Script,
    Frac,
    Sqrt,
    Delim,
    Accent,
    Matrix,
    Space,
    StyleSwitch
  };
  Kind kind = Row;
  std::vector<std::unique_ptr<AstNode>> children;

  // Atom
  std::string text;
  MathClass mclass = MathClass::Ord;
  FontStyle fstyle = FontStyle::MathItalic;
  bool bigOp = false;
  int8_t limitsHint = 0; // 0=auto, 1=\limits, -1=\nolimits

  // Script
  std::unique_ptr<AstNode> base;
  std::unique_ptr<AstNode> sup;
  std::unique_ptr<AstNode> sub;

  // Frac
  std::unique_ptr<AstNode> num;
  std::unique_ptr<AstNode> den;
  bool hasBar = true;
  int fracStyle = 0; // 0=auto, 1=display, 2=text
  bool hasParens = false;

  // Sqrt
  std::unique_ptr<AstNode> rad;
  std::unique_ptr<AstNode> index;

  // Delim
  std::string leftDelim;
  std::string rightDelim;
  std::unique_ptr<AstNode> body;
  double fixedScale = 0.0; // >0 for \big/\Big/...

  // Accent
  AccentKind accentKind = AccentKind::Vec;

  // Matrix
  enum Align { Left, Center, Right };
  std::vector<std::vector<std::unique_ptr<AstNode>>> rows;
  std::vector<Align> colAligns;
  bool isAlignEnv = false;
  bool smallMatrix = false;

  // Space
  double emWidth = 0.0;

  // StyleSwitch
  int styleMode = 0; // 0=display, 1=text, 2=script, 3=scriptscript
};

struct SymbolEntry {
  const char *cmd;
  const char *utf8;
  MathClass mclass;
  FontStyle fstyle;
  bool bigOp;
  int8_t defaultLimits; // 1=above/below in displayStyle, -1=side
};

const SymbolEntry *lookupSymbol(const std::string &cmd) {
  static const std::unordered_map<std::string, SymbolEntry> tbl = {
      // Lowercase Greek (italic)
      {"alpha", {"alpha", "α", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"beta", {"beta", "β", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"gamma", {"gamma", "γ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"delta", {"delta", "δ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"epsilon", {"epsilon", "ϵ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"varepsilon", {"varepsilon", "ε", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"zeta", {"zeta", "ζ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"eta", {"eta", "η", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"theta", {"theta", "θ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"vartheta", {"vartheta", "ϑ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"iota", {"iota", "ι", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"kappa", {"kappa", "κ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"lambda", {"lambda", "λ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"mu", {"mu", "μ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"nu", {"nu", "ν", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"xi", {"xi", "ξ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"pi", {"pi", "π", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"varpi", {"varpi", "ϖ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"rho", {"rho", "ρ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"varrho", {"varrho", "ϱ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"sigma", {"sigma", "σ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"varsigma", {"varsigma", "ς", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"tau", {"tau", "τ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"upsilon", {"upsilon", "υ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"phi", {"phi", "ϕ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"varphi", {"varphi", "φ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"chi", {"chi", "χ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"psi", {"psi", "ψ", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"omega", {"omega", "ω", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      // Uppercase Greek (upright Roman)
      {"Gamma", {"Gamma", "Γ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Delta", {"Delta", "Δ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Theta", {"Theta", "Θ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Lambda", {"Lambda", "Λ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Xi", {"Xi", "Ξ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Pi", {"Pi", "Π", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Sigma", {"Sigma", "Σ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Upsilon", {"Upsilon", "Υ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Phi", {"Phi", "Φ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Psi", {"Psi", "Ψ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Omega", {"Omega", "Ω", MathClass::Ord, FontStyle::Roman, false, 0}},
      // Big operators
      {"sum", {"sum", "∑", MathClass::Op, FontStyle::Roman, true, 1}},
      {"prod", {"prod", "∏", MathClass::Op, FontStyle::Roman, true, 1}},
      {"coprod", {"coprod", "∐", MathClass::Op, FontStyle::Roman, true, 1}},
      {"int", {"int", "∫", MathClass::Op, FontStyle::Roman, true, -1}},
      {"iint", {"iint", "∬", MathClass::Op, FontStyle::Roman, true, -1}},
      {"iiint", {"iiint", "∭", MathClass::Op, FontStyle::Roman, true, -1}},
      {"oint", {"oint", "∮", MathClass::Op, FontStyle::Roman, true, -1}},
      {"bigcup", {"bigcup", "⋃", MathClass::Op, FontStyle::Roman, true, 1}},
      {"bigcap", {"bigcap", "⋂", MathClass::Op, FontStyle::Roman, true, 1}},
      {"bigoplus", {"bigoplus", "⨁", MathClass::Op, FontStyle::Roman, true, 1}},
      {"bigotimes", {"bigotimes", "⨂", MathClass::Op, FontStyle::Roman, true, 1}},
      {"bigvee", {"bigvee", "⋁", MathClass::Op, FontStyle::Roman, true, 1}},
      {"bigwedge", {"bigwedge", "⋀", MathClass::Op, FontStyle::Roman, true, 1}},
      {"bigsqcup", {"bigsqcup", "⨆", MathClass::Op, FontStyle::Roman, true, 1}},
      // Named upright operators
      {"sin", {"sin", "sin", MathClass::Op, FontStyle::Roman, false, -1}},
      {"cos", {"cos", "cos", MathClass::Op, FontStyle::Roman, false, -1}},
      {"tan", {"tan", "tan", MathClass::Op, FontStyle::Roman, false, -1}},
      {"cot", {"cot", "cot", MathClass::Op, FontStyle::Roman, false, -1}},
      {"sec", {"sec", "sec", MathClass::Op, FontStyle::Roman, false, -1}},
      {"csc", {"csc", "csc", MathClass::Op, FontStyle::Roman, false, -1}},
      {"arcsin", {"arcsin", "arcsin", MathClass::Op, FontStyle::Roman, false, -1}},
      {"arccos", {"arccos", "arccos", MathClass::Op, FontStyle::Roman, false, -1}},
      {"arctan", {"arctan", "arctan", MathClass::Op, FontStyle::Roman, false, -1}},
      {"sinh", {"sinh", "sinh", MathClass::Op, FontStyle::Roman, false, -1}},
      {"cosh", {"cosh", "cosh", MathClass::Op, FontStyle::Roman, false, -1}},
      {"tanh", {"tanh", "tanh", MathClass::Op, FontStyle::Roman, false, -1}},
      {"log", {"log", "log", MathClass::Op, FontStyle::Roman, false, -1}},
      {"ln", {"ln", "ln", MathClass::Op, FontStyle::Roman, false, -1}},
      {"lg", {"lg", "lg", MathClass::Op, FontStyle::Roman, false, -1}},
      {"exp", {"exp", "exp", MathClass::Op, FontStyle::Roman, false, -1}},
      {"lim", {"lim", "lim", MathClass::Op, FontStyle::Roman, false, 1}},
      {"limsup", {"limsup", "lim sup", MathClass::Op, FontStyle::Roman, false, 1}},
      {"liminf", {"liminf", "lim inf", MathClass::Op, FontStyle::Roman, false, 1}},
      {"max", {"max", "max", MathClass::Op, FontStyle::Roman, false, 1}},
      {"min", {"min", "min", MathClass::Op, FontStyle::Roman, false, 1}},
      {"sup", {"sup", "sup", MathClass::Op, FontStyle::Roman, false, 1}},
      {"inf", {"inf", "inf", MathClass::Op, FontStyle::Roman, false, 1}},
      {"det", {"det", "det", MathClass::Op, FontStyle::Roman, false, 1}},
      {"dim", {"dim", "dim", MathClass::Op, FontStyle::Roman, false, -1}},
      {"ker", {"ker", "ker", MathClass::Op, FontStyle::Roman, false, -1}},
      {"deg", {"deg", "deg", MathClass::Op, FontStyle::Roman, false, -1}},
      {"gcd", {"gcd", "gcd", MathClass::Op, FontStyle::Roman, false, 1}},
      {"arg", {"arg", "arg", MathClass::Op, FontStyle::Roman, false, -1}},
      {"Pr", {"Pr", "Pr", MathClass::Op, FontStyle::Roman, false, 1}},
      {"rank", {"rank", "rank", MathClass::Op, FontStyle::Roman, false, -1}},
      {"tr", {"tr", "tr", MathClass::Op, FontStyle::Roman, false, -1}},
      {"mod", {"mod", "mod", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"bmod", {"bmod", "mod", MathClass::Bin, FontStyle::Roman, false, 0}},
      // Binary ops
      {"pm", {"pm", "±", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"mp", {"mp", "∓", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"times", {"times", "×", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"div", {"div", "÷", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"cdot", {"cdot", "·", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"ast", {"ast", "∗", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"star", {"star", "⋆", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"circ", {"circ", "∘", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"bullet", {"bullet", "•", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"oplus", {"oplus", "⊕", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"ominus", {"ominus", "⊖", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"otimes", {"otimes", "⊗", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"oslash", {"oslash", "⊘", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"odot", {"odot", "⊙", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"cup", {"cup", "∪", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"cap", {"cap", "∩", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"setminus", {"setminus", "∖", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"wedge", {"wedge", "∧", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"land", {"land", "∧", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"vee", {"vee", "∨", MathClass::Bin, FontStyle::Roman, false, 0}},
      {"lor", {"lor", "∨", MathClass::Bin, FontStyle::Roman, false, 0}},
      // Relations
      {"le", {"le", "≤", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"leq", {"leq", "≤", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"leqslant", {"leqslant", "⩽", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"ge", {"ge", "≥", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"geq", {"geq", "≥", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"geqslant", {"geqslant", "⩾", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"ne", {"ne", "≠", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"neq", {"neq", "≠", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"approx", {"approx", "≈", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"equiv", {"equiv", "≡", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"sim", {"sim", "∼", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"simeq", {"simeq", "≃", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"cong", {"cong", "≅", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"propto", {"propto", "∝", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"ll", {"ll", "≪", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"gg", {"gg", "≫", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"subset", {"subset", "⊂", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"supset", {"supset", "⊃", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"subseteq", {"subseteq", "⊆", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"supseteq", {"supseteq", "⊇", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"in", {"in", "∈", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"ni", {"ni", "∋", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"notin", {"notin", "∉", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"perp", {"perp", "⊥", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"parallel", {"parallel", "∥", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"mid", {"mid", "∣", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"models", {"models", "⊨", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"vdash", {"vdash", "⊢", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"dashv", {"dashv", "⊣", MathClass::Rel, FontStyle::Roman, false, 0}},
      // Arrows
      {"to", {"to", "→", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"rightarrow", {"rightarrow", "→", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"leftarrow", {"leftarrow", "←", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"gets", {"gets", "←", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"leftrightarrow", {"leftrightarrow", "↔", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"longrightarrow", {"longrightarrow", "⟶", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"longleftarrow", {"longleftarrow", "⟵", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"Rightarrow", {"Rightarrow", "⇒", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"implies", {"implies", "⟹", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"Leftarrow", {"Leftarrow", "⇐", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"Leftrightarrow", {"Leftrightarrow", "⇔", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"iff", {"iff", "⟺", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"mapsto", {"mapsto", "↦", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"uparrow", {"uparrow", "↑", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"downarrow", {"downarrow", "↓", MathClass::Rel, FontStyle::Roman, false, 0}},
      // Logic, sets, geometry, calculus, punctuation
      {"infty", {"infty", "∞", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"partial", {"partial", "∂", MathClass::Ord, FontStyle::MathItalic, false, 0}},
      {"nabla", {"nabla", "∇", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"forall", {"forall", "∀", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"exists", {"exists", "∃", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"nexists", {"nexists", "∄", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"emptyset", {"emptyset", "∅", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"varnothing", {"varnothing", "∅", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"neg", {"neg", "¬", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"lnot", {"lnot", "¬", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"therefore", {"therefore", "∴", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"because", {"because", "∵", MathClass::Rel, FontStyle::Roman, false, 0}},
      {"angle", {"angle", "∠", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"triangle", {"triangle", "△", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"square", {"square", "□", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"hbar", {"hbar", "ℏ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"ell", {"ell", "ℓ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Re", {"Re", "ℜ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"Im", {"Im", "ℑ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"aleph", {"aleph", "ℵ", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"wp", {"wp", "℘", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"dots", {"dots", "…", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"ldots", {"ldots", "…", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"cdots", {"cdots", "⋯", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"vdots", {"vdots", "⋮", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"ddots", {"ddots", "⋱", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"degree", {"degree", "°", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"prime", {"prime", "′", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"checkmark", {"checkmark", "✓", MathClass::Ord, FontStyle::Roman, false, 0}},
      // Delimiter glyphs & escapes
      {"langle", {"langle", "⟨", MathClass::Open, FontStyle::Roman, false, 0}},
      {"rangle", {"rangle", "⟩", MathClass::Close, FontStyle::Roman, false, 0}},
      {"lfloor", {"lfloor", "⌊", MathClass::Open, FontStyle::Roman, false, 0}},
      {"rfloor", {"rfloor", "⌋", MathClass::Close, FontStyle::Roman, false, 0}},
      {"lceil", {"lceil", "⌈", MathClass::Open, FontStyle::Roman, false, 0}},
      {"rceil", {"rceil", "⌉", MathClass::Close, FontStyle::Roman, false, 0}},
      {"{", {"{", "{", MathClass::Open, FontStyle::Roman, false, 0}},
      {"}", {"}", "}", MathClass::Close, FontStyle::Roman, false, 0}},
      {"|", {"|", "‖", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"lVert", {"lVert", "‖", MathClass::Open, FontStyle::Roman, false, 0}},
      {"rVert", {"rVert", "‖", MathClass::Close, FontStyle::Roman, false, 0}},
      {"lvert", {"lvert", "|", MathClass::Open, FontStyle::Roman, false, 0}},
      {"rvert", {"rvert", "|", MathClass::Close, FontStyle::Roman, false, 0}},
      {"%", {"%", "%", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"$", {"$", "$", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"&", {"&", "&", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"#", {"#", "#", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"_", {"_", "_", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"backslash", {"backslash", "\\", MathClass::Ord, FontStyle::Roman, false, 0}},
      {"colon", {"colon", ":", MathClass::Punct, FontStyle::Roman, false, 0}},
  };
  auto it = tbl.find(cmd);
  return (it == tbl.end()) ? nullptr : &it->second;
}

std::string mapBlackboardChar(char c) {
  switch (c) {
  case 'C': return "ℂ";
  case 'H': return "ℍ";
  case 'N': return "ℕ";
  case 'P': return "ℙ";
  case 'Q': return "ℚ";
  case 'R': return "ℝ";
  case 'Z': return "ℤ";
  default:
    if (c >= 'A' && c <= 'Z') {
      uint32_t cp = 0x1D538u + static_cast<uint32_t>(c - 'A');
      std::string s;
      s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      return s;
    }
    return std::string(1, c);
  }
}

std::string mapScriptChar(char c) {
  switch (c) {
  case 'B': return "ℬ";
  case 'E': return "ℰ";
  case 'F': return "ℱ";
  case 'H': return "ℋ";
  case 'I': return "ℐ";
  case 'L': return "ℒ";
  case 'M': return "ℳ";
  case 'R': return "ℛ";
  default:
    if (c >= 'A' && c <= 'Z') {
      uint32_t cp = 0x1D49Cu + static_cast<uint32_t>(c - 'A');
      std::string s;
      s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      return s;
    }
    return std::string(1, c);
  }
}

std::string mapFrakturChar(char c) {
  switch (c) {
  case 'C': return "ℭ";
  case 'H': return "ℌ";
  case 'I': return "ℑ";
  case 'R': return "ℜ";
  case 'Z': return "ℨ";
  default:
    if (c >= 'A' && c <= 'Z') {
      uint32_t cp = 0x1D504u + static_cast<uint32_t>(c - 'A');
      std::string s;
      s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      return s;
    }
    if (c >= 'a' && c <= 'z') {
      uint32_t cp = 0x1D51Eu + static_cast<uint32_t>(c - 'a');
      std::string s;
      s.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      s.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      return s;
    }
    return std::string(1, c);
  }
}

class TeXParser {
public:
  TeXParser(const std::string &src, const std::vector<Token> &toks)
      : src_(src), toks_(toks) {}

  std::unique_ptr<AstNode> parseAll() {
    return parseSequence("", "", false, 0);
  }

private:
  const std::string &src_;
  const std::vector<Token> &toks_;
  size_t idx_ = 0;

  const Token &peek(size_t off = 0) const {
    if (idx_ + off >= toks_.size())
      return toks_.back();
    return toks_[idx_ + off];
  }

  Token advance() {
    const Token &t = peek();
    if (idx_ + 1 < toks_.size())
      ++idx_;
    return t;
  }

  // Extract raw brace-delimited string directly from src_ (preserving spaces/UTF-8)
  std::string scanRawBraceGroup(size_t afterCmdByte) {
    size_t p = afterCmdByte;
    while (p < src_.size() &&
           (src_[p] == ' ' || src_[p] == '\t' || src_[p] == '\r' ||
            src_[p] == '\n')) {
      ++p;
    }
    if (p >= src_.size()) {
      idx_ = toks_.size() - 1;
      return "";
    }
    if (src_[p] != '{') {
      // Single token fallback
      Token t = advance();
      return t.text;
    }
    ++p; // skip '{'
    size_t contentStart = p;
    int braceDepth = 1;
    std::string out;
    while (p < src_.size() && braceDepth > 0) {
      if (src_[p] == '\\' && p + 1 < src_.size()) {
        char nx = src_[p + 1];
        if (nx == '{' || nx == '}' || nx == '%' || nx == '$' || nx == '&' ||
            nx == '#' || nx == '_') {
          out.push_back(nx);
          p += 2;
          continue;
        }
        if (nx == ' ') {
          out.push_back(' ');
          p += 2;
          continue;
        }
      }
      if (src_[p] == '{') {
        ++braceDepth;
        out.push_back('{');
        ++p;
      } else if (src_[p] == '}') {
        --braceDepth;
        if (braceDepth > 0)
          out.push_back('}');
        ++p;
      } else {
        size_t cl = utf8CharBytes(src_, p);
        out.append(src_, p, cl);
        p += cl;
      }
    }
    (void)contentStart;
    while (idx_ + 1 < toks_.size() && toks_[idx_].pos < p)
      ++idx_;
    return out;
  }

  std::string parseDelimiterToken() {
    const Token &t = peek();
    if (t.kind == Token::Eof || t.kind == Token::RBrace)
      return ".";
    advance();
    if (t.kind == Token::Cmd) {
      if (t.text == "{" || t.text == "lbrace")
        return "{";
      if (t.text == "}" || t.text == "rbrace")
        return "}";
      if (t.text == "|" || t.text == "lVert" || t.text == "rVert" ||
          t.text == "Vert")
        return "‖";
      if (t.text == "lvert" || t.text == "rvert")
        return "|";
      if (t.text == "langle")
        return "⟨";
      if (t.text == "rangle")
        return "⟩";
      if (t.text == "lfloor")
        return "⌊";
      if (t.text == "rfloor")
        return "⌋";
      if (t.text == "lceil")
        return "⌈";
      if (t.text == "rceil")
        return "⌉";
      if (t.text == "backslash")
        return "\\";
      return ".";
    }
    if (t.kind == Token::Char)
      return t.text;
    return ".";
  }

  std::string extractSimpleArgText() {
    if (peek().kind == Token::LBrace) {
      size_t endByte = peek().pos;
      return scanRawBraceGroup(endByte);
    }
    if (peek().kind != Token::Eof)
      return advance().text;
    return "";
  }

  void applyTransformToNode(AstNode *node, const std::string &mode) {
    if (!node)
      return;
    if (node->kind == AstNode::Atom) {
      if (mode == "mathbf" || mode == "boldsymbol" || mode == "bm") {
        node->fstyle = FontStyle::Bold;
      } else if (mode == "mathrm") {
        node->fstyle = FontStyle::Roman;
      } else if (mode == "mathit") {
        node->fstyle = FontStyle::MathItalic;
      } else if (mode == "mathsf") {
        node->fstyle = FontStyle::Sans;
      } else if (mode == "mathtt") {
        node->fstyle = FontStyle::Mono;
      } else if (mode == "mathbb" && node->text.size() == 1) {
        node->text = mapBlackboardChar(node->text[0]);
        node->fstyle = FontStyle::Roman;
      } else if (mode == "mathcal" && node->text.size() == 1) {
        node->text = mapScriptChar(node->text[0]);
        node->fstyle = FontStyle::Roman;
      } else if (mode == "mathfrak" && node->text.size() == 1) {
        node->text = mapFrakturChar(node->text[0]);
        node->fstyle = FontStyle::Roman;
      }
      return;
    }
    for (auto &c : node->children)
      applyTransformToNode(c.get(), mode);
    applyTransformToNode(node->base.get(), mode);
    applyTransformToNode(node->sup.get(), mode);
    applyTransformToNode(node->sub.get(), mode);
    applyTransformToNode(node->num.get(), mode);
    applyTransformToNode(node->den.get(), mode);
    applyTransformToNode(node->rad.get(), mode);
    applyTransformToNode(node->body.get(), mode);
  }

  bool isRowStop(const std::string &stopEnv, const std::string &stopCmd,
                 bool stopOnBrace) const {
    const Token &t = peek();
    if (t.kind == Token::Eof)
      return true;
    if (stopOnBrace && t.kind == Token::RBrace)
      return true;
    if (!stopCmd.empty() && t.kind == Token::Cmd && t.text == stopCmd)
      return true;
    if (!stopEnv.empty() && t.kind == Token::Cmd && t.text == "end")
      return true;
    return false;
  }

  std::unique_ptr<AstNode> parseSequence(const std::string &stopEnv,
                                         const std::string &stopCmd,
                                         bool stopOnBrace, int depth) {
    auto row = std::make_unique<AstNode>();
    row->kind = AstNode::Row;
    if (depth > 32)
      return row;

    while (!isRowStop(stopEnv, stopCmd, stopOnBrace)) {
      const Token &t = peek();
      if (t.kind == Token::Cmd &&
          (t.text == "over" || t.text == "atop" || t.text == "choose")) {
        std::string op = advance().text;
        auto numRow = std::make_unique<AstNode>();
        numRow->kind = AstNode::Row;
        numRow->children = std::move(row->children);
        row->children.clear();

        auto denRow = parseSequence(stopEnv, stopCmd, stopOnBrace, depth + 1);
        auto fr = std::make_unique<AstNode>();
        fr->kind = AstNode::Frac;
        fr->num = std::move(numRow);
        fr->den = std::move(denRow);
        fr->hasBar = (op == "over");
        fr->hasParens = (op == "choose");
        row->children.push_back(std::move(fr));
        break;
      }

      auto item = parseWithScripts(depth);
      if (item) {
        row->children.push_back(std::move(item));
      } else {
        // Safety forward progress on unexpected token
        if (!isRowStop(stopEnv, stopCmd, stopOnBrace))
          advance();
      }
    }
    return row;
  }

  std::unique_ptr<AstNode> parseGroupOrSingle(int depth) {
    if (depth > 32)
      return std::make_unique<AstNode>();
    if (peek().kind == Token::LBrace) {
      advance();
      auto seq = parseSequence("", "", true, depth + 1);
      if (peek().kind == Token::RBrace)
        advance();
      return seq;
    }
    if (peek().kind == Token::Eof || peek().kind == Token::RBrace) {
      return std::make_unique<AstNode>();
    }
    return parsePrimary(depth + 1);
  }

  std::unique_ptr<AstNode> parseWithScripts(int depth) {
    auto base = parsePrimary(depth);
    if (!base)
      return nullptr;

    std::unique_ptr<AstNode> sup;
    std::unique_ptr<AstNode> sub;
    std::string primes;

    while (peek().kind == Token::Caret || peek().kind == Token::Underscore ||
           peek().kind == Token::Prime ||
           (peek().kind == Token::Cmd &&
            (peek().text == "limits" || peek().text == "nolimits"))) {
      const Token &t = peek();
      if (t.kind == Token::Cmd) {
        std::string c = advance().text;
        if (base->kind == AstNode::Atom)
          base->limitsHint = (c == "limits") ? 1 : -1;
        continue;
      }
      if (t.kind == Token::Prime) {
        advance();
        primes += "′";
        continue;
      }
      if (t.kind == Token::Caret) {
        advance();
        auto arg = parseGroupOrSingle(depth + 1);
        if (!sup)
          sup = std::move(arg);
        continue;
      }
      if (t.kind == Token::Underscore) {
        advance();
        auto arg = parseGroupOrSingle(depth + 1);
        if (!sub)
          sub = std::move(arg);
        continue;
      }
    }

    if (!primes.empty()) {
      auto pAtom = std::make_unique<AstNode>();
      pAtom->kind = AstNode::Atom;
      pAtom->text = primes;
      pAtom->fstyle = FontStyle::Roman;
      if (!sup) {
        sup = std::move(pAtom);
      } else {
        auto r = std::make_unique<AstNode>();
        r->kind = AstNode::Row;
        r->children.push_back(std::move(pAtom));
        r->children.push_back(std::move(sup));
        sup = std::move(r);
      }
    }

    if (!sup && !sub)
      return base;

    auto sc = std::make_unique<AstNode>();
    sc->kind = AstNode::Script;
    sc->base = std::move(base);
    sc->sup = std::move(sup);
    sc->sub = std::move(sub);
    return sc;
  }

  std::unique_ptr<AstNode> parseMatrixEnv(const std::string &envName,
                                          int depth) {
    auto mat = std::make_unique<AstNode>();
    mat->kind = AstNode::Matrix;

    AstNode::Align defaultAlign = AstNode::Center;
    if (envName == "pmatrix") {
      mat->leftDelim = "(";
      mat->rightDelim = ")";
    } else if (envName == "bmatrix") {
      mat->leftDelim = "[";
      mat->rightDelim = "]";
    } else if (envName == "Bmatrix") {
      mat->leftDelim = "{";
      mat->rightDelim = "}";
    } else if (envName == "vmatrix") {
      mat->leftDelim = "|";
      mat->rightDelim = "|";
    } else if (envName == "Vmatrix") {
      mat->leftDelim = "‖";
      mat->rightDelim = "‖";
    } else if (envName == "smallmatrix") {
      mat->smallMatrix = true;
    } else if (envName == "cases") {
      mat->leftDelim = "{";
      mat->rightDelim = ".";
      defaultAlign = AstNode::Left;
    } else if (envName == "align" || envName == "align*" ||
               envName == "aligned" || envName == "eqnarray" ||
               envName == "eqnarray*") {
      mat->isAlignEnv = true;
    } else if (envName == "array") {
      std::string colSpec = extractSimpleArgText();
      for (char ch : colSpec) {
        if (ch == 'l')
          mat->colAligns.push_back(AstNode::Left);
        else if (ch == 'r')
          mat->colAligns.push_back(AstNode::Right);
        else if (ch == 'c')
          mat->colAligns.push_back(AstNode::Center);
      }
    }

    std::vector<std::unique_ptr<AstNode>> curRow;
    auto pushCurCell = [&](std::unique_ptr<AstNode> cell) {
      if (!cell) {
        cell = std::make_unique<AstNode>();
        cell->kind = AstNode::Row;
      }
      curRow.push_back(std::move(cell));
    };

    auto curCell = std::make_unique<AstNode>();
    curCell->kind = AstNode::Row;

    while (peek().kind != Token::Eof && depth <= 32) {
      const Token &t = peek();
      if (t.kind == Token::Cmd && t.text == "end") {
        advance();
        extractSimpleArgText(); // consume {envName}
        break;
      }
      if (t.kind == Token::Cmd && t.text == "\\") {
        advance();
        // Skip optional [length] after '\\'
        if (peek().kind == Token::Char && peek().text == "[") {
          advance();
          while (peek().kind != Token::Eof &&
                 !(peek().kind == Token::Char && peek().text == "]")) {
            advance();
          }
          if (peek().kind == Token::Char && peek().text == "]")
            advance();
        }
        pushCurCell(std::move(curCell));
        mat->rows.push_back(std::move(curRow));
        curRow.clear();
        curCell = std::make_unique<AstNode>();
        curCell->kind = AstNode::Row;
        continue;
      }
      if (t.kind == Token::Amp) {
        advance();
        pushCurCell(std::move(curCell));
        curCell = std::make_unique<AstNode>();
        curCell->kind = AstNode::Row;
        continue;
      }
      if (t.kind == Token::RBrace) {
        advance();
        continue;
      }
      auto item = parseWithScripts(depth + 1);
      if (item) {
        curCell->children.push_back(std::move(item));
      } else if (peek().kind != Token::Eof) {
        advance();
      }
    }

    if (!curCell->children.empty() || !curRow.empty()) {
      pushCurCell(std::move(curCell));
      mat->rows.push_back(std::move(curRow));
    }

    size_t maxCols = 0;
    for (const auto &r : mat->rows)
      maxCols = std::max(maxCols, r.size());
    if (mat->colAligns.empty()) {
      for (size_t c = 0; c < maxCols; ++c) {
        if (mat->isAlignEnv)
          mat->colAligns.push_back((c % 2 == 0) ? AstNode::Right
                                                : AstNode::Left);
        else
          mat->colAligns.push_back(defaultAlign);
      }
    }
    return mat;
  }

  std::unique_ptr<AstNode> parsePrimary(int depth) {
    if (depth > 32)
      return nullptr;
    const Token &t = peek();
    if (t.kind == Token::Eof || t.kind == Token::RBrace ||
        t.kind == Token::Amp) {
      return nullptr;
    }

    if (t.kind == Token::LBrace) {
      advance();
      auto seq = parseSequence("", "", true, depth + 1);
      if (peek().kind == Token::RBrace)
        advance();
      return seq;
    }

    if (t.kind == Token::Char) {
      Token ch = advance();
      auto node = std::make_unique<AstNode>();
      node->kind = AstNode::Atom;
      node->text = ch.text;
      if (ch.text.size() == 1) {
        char c = ch.text[0];
        if ((c >= '0' && c <= '9') || c == '.') {
          node->mclass = MathClass::Ord;
          node->fstyle = FontStyle::Roman;
        } else if (c == '+' || c == '-' || c == '*') {
          node->mclass = MathClass::Bin;
          node->fstyle = FontStyle::Roman;
          if (c == '-')
            node->text = "−";
        } else if (c == '=' || c == '<' || c == '>') {
          node->mclass = MathClass::Rel;
          node->fstyle = FontStyle::Roman;
        } else if (c == '(' || c == '[') {
          node->mclass = MathClass::Open;
          node->fstyle = FontStyle::Roman;
        } else if (c == ')' || c == ']' || c == '!') {
          node->mclass = MathClass::Close;
          node->fstyle = FontStyle::Roman;
        } else if (c == ',' || c == ';' || c == ':') {
          node->mclass = MathClass::Punct;
          node->fstyle = FontStyle::Roman;
        } else if (c == '|') {
          node->mclass = MathClass::Ord;
          node->fstyle = FontStyle::Roman;
        } else if (std::isalpha(static_cast<unsigned char>(c))) {
          node->mclass = MathClass::Ord;
          node->fstyle = FontStyle::MathItalic;
        } else {
          node->mclass = MathClass::Ord;
          node->fstyle = FontStyle::Roman;
        }
      } else {
        // Non-ASCII UTF-8 math/Unicode characters
        node->mclass = MathClass::Ord;
        node->fstyle = FontStyle::Roman;
      }
      return node;
    }

    if (t.kind != Token::Cmd) {
      advance();
      return nullptr;
    }

    Token cmdTok = advance();
    const std::string &cmd = cmdTok.text;

    // Spaces
    if (cmd == "," || cmd == "thinspace") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = 0.17;
      return sp;
    }
    if (cmd == ":") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = 0.22;
      return sp;
    }
    if (cmd == ";") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = 0.28;
      return sp;
    }
    if (cmd == "!") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = -0.14;
      return sp;
    }
    if (cmd == " " || cmd == "~") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = 0.30;
      return sp;
    }
    if (cmd == "quad") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = 0.95;
      return sp;
    }
    if (cmd == "qquad") {
      auto sp = std::make_unique<AstNode>();
      sp->kind = AstNode::Space;
      sp->emWidth = 1.90;
      return sp;
    }

    // Style switches
    if (cmd == "displaystyle" || cmd == "textstyle" || cmd == "scriptstyle" ||
        cmd == "scriptscriptstyle") {
      auto st = std::make_unique<AstNode>();
      st->kind = AstNode::StyleSwitch;
      st->styleMode = (cmd == "displaystyle")    ? 0
                      : (cmd == "textstyle")     ? 1
                      : (cmd == "scriptstyle")   ? 2
                                                 : 3;
      return st;
    }

    // Fractions & binomials
    if (cmd == "frac" || cmd == "dfrac" || cmd == "tfrac" || cmd == "binom" ||
        cmd == "dbinom" || cmd == "tbinom") {
      auto fr = std::make_unique<AstNode>();
      fr->kind = AstNode::Frac;
      fr->hasBar = (cmd == "frac" || cmd == "dfrac" || cmd == "tfrac");
      fr->hasParens = (cmd == "binom" || cmd == "dbinom" || cmd == "tbinom");
      fr->fracStyle = (cmd == "dfrac" || cmd == "dbinom")   ? 1
                      : (cmd == "tfrac" || cmd == "tbinom") ? 2
                                                            : 0;
      fr->num = parseGroupOrSingle(depth + 1);
      fr->den = parseGroupOrSingle(depth + 1);
      return fr;
    }

    // Square root / n-th root
    if (cmd == "sqrt") {
      auto sq = std::make_unique<AstNode>();
      sq->kind = AstNode::Sqrt;
      if (peek().kind == Token::Char && peek().text == "[") {
        advance();
        auto idxRow = std::make_unique<AstNode>();
        idxRow->kind = AstNode::Row;
        while (peek().kind != Token::Eof &&
               !(peek().kind == Token::Char && peek().text == "]") &&
               peek().kind != Token::RBrace) {
          auto it = parseWithScripts(depth + 1);
          if (it)
            idxRow->children.push_back(std::move(it));
          else if (peek().kind != Token::Eof)
            advance();
        }
        if (peek().kind == Token::Char && peek().text == "]")
          advance();
        sq->index = std::move(idxRow);
      }
      sq->rad = parseGroupOrSingle(depth + 1);
      return sq;
    }

    // Stretchy \left ... \right delimiters
    if (cmd == "left") {
      auto dl = std::make_unique<AstNode>();
      dl->kind = AstNode::Delim;
      dl->leftDelim = parseDelimiterToken();
      dl->body = parseSequence("", "right", false, depth + 1);
      if (peek().kind == Token::Cmd && peek().text == "right") {
        advance();
        dl->rightDelim = parseDelimiterToken();
      } else {
        dl->rightDelim = ".";
      }
      return dl;
    }

    // Sized delimiters (\big, \Big, \bigg, \Bigg and *l/*r variants)
    if (cmd == "big" || cmd == "bigl" || cmd == "bigr" || cmd == "Big" ||
        cmd == "Bigl" || cmd == "Bigr" || cmd == "bigg" || cmd == "biggl" ||
        cmd == "biggr" || cmd == "Bigg" || cmd == "Biggl" || cmd == "Biggr") {
      auto dl = std::make_unique<AstNode>();
      dl->kind = AstNode::Delim;
      dl->leftDelim = parseDelimiterToken();
      dl->rightDelim = ".";
      dl->fixedScale = (cmd[0] == 'b' && cmd.size() >= 4 && cmd[3] == 'g') ? 1.85
                       : (cmd[0] == 'B' && cmd.size() >= 4 && cmd[3] == 'g')
                           ? 2.25
                       : (cmd[0] == 'B') ? 1.50
                                         : 1.20;
      return dl;
    }

    // Text commands (preserving UTF-8 Cyrillic & whitespace)
    if (cmd == "text" || cmd == "textrm" || cmd == "textbf" ||
        cmd == "textit" || cmd == "mbox" || cmd == "operatorname") {
      size_t endByte = cmdTok.pos + 1 + cmd.size();
      std::string txt = scanRawBraceGroup(endByte);
      auto node = std::make_unique<AstNode>();
      node->kind = AstNode::Atom;
      node->text = txt;
      node->mclass = (cmd == "operatorname") ? MathClass::Op : MathClass::Ord;
      node->fstyle = (cmd == "textbf")   ? FontStyle::Bold
                     : (cmd == "textit") ? FontStyle::MathItalic
                                         : FontStyle::Text;
      return node;
    }

    // Math font style commands
    if (cmd == "mathbf" || cmd == "boldsymbol" || cmd == "bm" ||
        cmd == "mathrm" || cmd == "mathit" || cmd == "mathsf" ||
        cmd == "mathtt" || cmd == "mathbb" || cmd == "mathcal" ||
        cmd == "mathfrak") {
      auto child = parseGroupOrSingle(depth + 1);
      applyTransformToNode(child.get(), cmd);
      return child;
    }

    // Accents & over/under ornaments
    if (cmd == "vec" || cmd == "overrightarrow" || cmd == "hat" ||
        cmd == "widehat" || cmd == "bar" || cmd == "overline" ||
        cmd == "underline" || cmd == "tilde" || cmd == "widetilde" ||
        cmd == "dot" || cmd == "ddot" || cmd == "overbrace" ||
        cmd == "underbrace") {
      auto ac = std::make_unique<AstNode>();
      ac->kind = AstNode::Accent;
      if (cmd == "vec")
        ac->accentKind = AccentKind::Vec;
      else if (cmd == "overrightarrow")
        ac->accentKind = AccentKind::RightArrow;
      else if (cmd == "hat")
        ac->accentKind = AccentKind::Hat;
      else if (cmd == "widehat")
        ac->accentKind = AccentKind::WideHat;
      else if (cmd == "bar")
        ac->accentKind = AccentKind::Bar;
      else if (cmd == "overline")
        ac->accentKind = AccentKind::Overline;
      else if (cmd == "underline")
        ac->accentKind = AccentKind::Underline;
      else if (cmd == "tilde")
        ac->accentKind = AccentKind::Tilde;
      else if (cmd == "widetilde")
        ac->accentKind = AccentKind::WideTilde;
      else if (cmd == "dot")
        ac->accentKind = AccentKind::Dot;
      else if (cmd == "ddot")
        ac->accentKind = AccentKind::DDot;
      else if (cmd == "overbrace")
        ac->accentKind = AccentKind::OverBrace;
      else
        ac->accentKind = AccentKind::UnderBrace;
      ac->base = parseGroupOrSingle(depth + 1);
      return ac;
    }

    // Environments \begin{env}...\end{env}
    if (cmd == "begin") {
      std::string envName = extractSimpleArgText();
      return parseMatrixEnv(envName, depth + 1);
    }

    // Color commands: consume color name arg cleanly
    if (cmd == "textcolor") {
      extractSimpleArgText();
      return parseGroupOrSingle(depth + 1);
    }
    if (cmd == "color") {
      extractSimpleArgText();
      return nullptr;
    }
    if (cmd == "not") {
      if (const auto *sym = (peek().kind == Token::Cmd)
                                ? lookupSymbol(peek().text)
                                : nullptr) {
        if (std::string(sym->cmd) == "in") {
          advance();
          auto node = std::make_unique<AstNode>();
          node->kind = AstNode::Atom;
          node->text = "∉";
          node->mclass = MathClass::Rel;
          node->fstyle = FontStyle::Roman;
          return node;
        }
        if (std::string(sym->cmd) == "equiv") {
          advance();
          auto node = std::make_unique<AstNode>();
          node->kind = AstNode::Atom;
          node->text = "≢";
          node->mclass = MathClass::Rel;
          node->fstyle = FontStyle::Roman;
          return node;
        }
      } else if (peek().kind == Token::Char && peek().text == "=") {
        advance();
        auto node = std::make_unique<AstNode>();
        node->kind = AstNode::Atom;
        node->text = "≠";
        node->mclass = MathClass::Rel;
        node->fstyle = FontStyle::Roman;
        return node;
      }
      auto node = std::make_unique<AstNode>();
      node->kind = AstNode::Atom;
      node->text = "¬";
      node->mclass = MathClass::Ord;
      node->fstyle = FontStyle::Roman;
      return node;
    }

    // Symbol table lookup
    if (const SymbolEntry *sym = lookupSymbol(cmd)) {
      auto node = std::make_unique<AstNode>();
      node->kind = AstNode::Atom;
      node->text = sym->utf8;
      node->mclass = sym->mclass;
      node->fstyle = sym->fstyle;
      node->bigOp = sym->bigOp;
      node->limitsHint = sym->defaultLimits;
      return node;
    }

    // Unknown command: ignore formatting-only commands, render unknown text safely
    if (cmd == "phantom" || cmd == "hspace" || cmd == "vspace" ||
        cmd == "rule" || cmd == "label" || cmd == "tag") {
      if (peek().kind == Token::LBrace)
        extractSimpleArgText();
      return nullptr;
    }
    if (cmd == "middle" || cmd == "right" || cmd == "end") {
      return nullptr;
    }

    auto fallback = std::make_unique<AstNode>();
    fallback->kind = AstNode::Atom;
    fallback->text = "\\" + cmd;
    fallback->mclass = MathClass::Ord;
    fallback->fstyle = FontStyle::Roman;
    return fallback;
  }
};

// =========================================================================
// Box Builder (AST -> Positioned Operations Relative to Baseline y = 0)
// =========================================================================

struct Box {
  double width = 0.0;
  double ascent = 0.0;
  double descent = 0.0;
  double inkAscent = 0.0;
  double inkDescent = 0.0;
  double italicCorr = 0.0;
  MathClass firstClass = MathClass::Ord;
  MathClass lastClass = MathClass::Ord;
  bool empty = true;

  std::vector<TextOp> texts;
  std::vector<RuleOp> rules;
  std::vector<PathOp> paths;

  void appendOffset(Box &&other, double dx, double dy) {
    if (other.empty)
      return;
    for (auto &t : other.texts) {
      t.x += dx;
      t.y += dy;
      texts.push_back(t);
    }
    other.texts.clear();
    for (auto &r : other.rules) {
      r.x += dx;
      r.y += dy;
      rules.push_back(r);
    }
    for (auto &p : other.paths) {
      for (auto &c : p.cmds) {
        c.x1 += dx;
        c.y1 += dy;
        c.x2 += dx;
        c.y2 += dy;
        c.x3 += dx;
        c.y3 += dy;
      }
      paths.push_back(std::move(p));
    }
    empty = false;
  }

  ~Box() {
    for (auto &t : texts) {
      if (t.layout) {
        g_object_unref(t.layout);
        t.layout = nullptr;
      }
    }
  }
  Box() = default;
  Box(Box &&o) noexcept
      : width(o.width), ascent(o.ascent), descent(o.descent),
        inkAscent(o.inkAscent), inkDescent(o.inkDescent),
        italicCorr(o.italicCorr), firstClass(o.firstClass),
        lastClass(o.lastClass), empty(o.empty), texts(std::move(o.texts)),
        rules(std::move(o.rules)), paths(std::move(o.paths)) {
    o.texts.clear();
  }
  Box &operator=(Box &&o) noexcept {
    if (this != &o) {
      for (auto &t : texts) {
        if (t.layout)
          g_object_unref(t.layout);
      }
      width = o.width;
      ascent = o.ascent;
      descent = o.descent;
      inkAscent = o.inkAscent;
      inkDescent = o.inkDescent;
      italicCorr = o.italicCorr;
      firstClass = o.firstClass;
      lastClass = o.lastClass;
      empty = o.empty;
      texts = std::move(o.texts);
      rules = std::move(o.rules);
      paths = std::move(o.paths);
      o.texts.clear();
    }
    return *this;
  }
};

struct LayoutEnv {
  double fontSize = 15.0;
  bool displayStyle = true;
  int scriptDepth = 0;

  double axisH() const { return 0.28 * fontSize; }

  LayoutEnv childFraction() const {
    double s = displayStyle ? fontSize * 0.88 : fontSize * 0.74;
    return {std::max(8.5, s), false, std::min(2, scriptDepth + (displayStyle ? 0 : 1))};
  }

  LayoutEnv childScript() const {
    double scale = (scriptDepth == 0) ? 0.72 : 0.78;
    return {std::max(8.5, fontSize * scale), false, std::min(3, scriptDepth + 1)};
  }
};

Box measureTextBox(const std::string &txt, FontStyle fstyle, double fontSize,
                   MathClass mc) {
  Box b;
  b.firstClass = b.lastClass = mc;
  if (txt.empty()) {
    b.ascent = 0.72 * fontSize;
    b.descent = 0.22 * fontSize;
    return b;
  }

  const char *fam = mathSerifFamily();
  bool italic = false;
  bool bold = false;
  switch (fstyle) {
  case FontStyle::MathItalic:
    fam = mathSerifFamily();
    italic = true;
    break;
  case FontStyle::Roman:
    fam = mathSerifFamily();
    break;
  case FontStyle::Bold:
    fam = mathSerifFamily();
    bold = true;
    break;
  case FontStyle::BoldItalic:
    fam = mathSerifFamily();
    italic = true;
    bold = true;
    break;
  case FontStyle::Sans:
    fam = mathSansFamily();
    break;
  case FontStyle::Mono:
    fam = mathMonoFamily();
    break;
  case FontStyle::Text:
    fam = mathSansFamily();
    break;
  }

  PangoLayout *layout = pango_layout_new(mathPangoContext());
  pango_layout_set_font_description(layout,
                                    getMathFontDesc(fam, fontSize, italic, bold));
  pango_layout_set_text(layout, txt.c_str(), static_cast<int>(txt.size()));

  PangoLayoutIter *it = pango_layout_get_iter(layout);
  double basePx = static_cast<double>(pango_layout_iter_get_baseline(it)) /
                  PANGO_SCALE;
  pango_layout_iter_free(it);

  PangoRectangle ink{}, logical{};
  pango_layout_get_pixel_extents(layout, &ink, &logical);

  double leftPad = (ink.width > 0 && ink.x < 0) ? static_cast<double>(-ink.x)
                                                : 0.0;
  double rightExtent = std::max<double>(logical.width,
                                        ink.x + ink.width + leftPad);
  b.width = std::max(0.0, static_cast<double>(logical.width) + leftPad);
  b.ascent = std::max(0.68 * fontSize, basePx);
  b.descent =
      std::max(0.18 * fontSize, static_cast<double>(logical.height) - basePx);

  if (ink.width > 0 && ink.height > 0) {
    b.inkAscent = std::max(0.1 * fontSize, basePx - ink.y);
    b.inkDescent =
        std::max(0.0, static_cast<double>(ink.y + ink.height) - basePx);
  } else {
    b.inkAscent = b.ascent;
    b.inkDescent = b.descent;
  }
  b.italicCorr =
      italic ? std::max(0.08 * fontSize, rightExtent - b.width) : 0.0;
  b.empty = false;
  b.texts.push_back({layout, leftPad, -basePx});
  return b;
}

Box makeStretchyDelim(const std::string &delim, double topY, double botY,
                      double fontSize, MathClass mc) {
  Box b;
  b.firstClass = b.lastClass = mc;
  if (delim.empty() || delim == ".") {
    b.empty = true;
    return b;
  }

  double h = std::max(fontSize, botY - topY);
  if (h <= 1.38 * fontSize) {
    return measureTextBox(delim, FontStyle::Roman, fontSize, mc);
  }

  // Vector Cairo delimiters stay sharp and balanced at arbitrary height
  double yMid = 0.5 * (topY + botY);
  double lw = std::clamp(0.065 * fontSize, 1.15, 2.2);
  b.ascent = std::max(0.0, -topY);
  b.descent = std::max(0.0, botY);
  b.inkAscent = b.ascent;
  b.inkDescent = b.descent;
  b.empty = false;

  auto addStroke = [&](std::vector<PathCmd> cmds) {
    PathOp op;
    op.cmds = std::move(cmds);
    op.stroke = true;
    op.lineWidth = lw;
    op.roundCap = true;
    b.paths.push_back(std::move(op));
  };

  if (delim == "|" || delim == "∣") {
    double w = std::max(4.0, 0.28 * fontSize);
    addStroke({{PathCmd::MoveTo, w * 0.5, topY},
               {PathCmd::LineTo, w * 0.5, botY}});
    b.width = w;
  } else if (delim == "‖") {
    double w = std::max(7.0, 0.48 * fontSize);
    addStroke({{PathCmd::MoveTo, w * 0.32, topY},
               {PathCmd::LineTo, w * 0.32, botY}});
    addStroke({{PathCmd::MoveTo, w * 0.68, topY},
               {PathCmd::LineTo, w * 0.68, botY}});
    b.width = w;
  } else if (delim == "[" || delim == "⌊" || delim == "⌈") {
    double w = std::clamp(0.32 * fontSize + 0.04 * h, 5.5, 11.0);
    std::vector<PathCmd> cmds;
    double xL = 2.0;
    double xR = w - 1.5;
    if (delim == "[") {
      cmds = {{PathCmd::MoveTo, xR, topY},
              {PathCmd::LineTo, xL, topY},
              {PathCmd::LineTo, xL, botY},
              {PathCmd::LineTo, xR, botY}};
    } else if (delim == "⌊") {
      cmds = {{PathCmd::MoveTo, xL, topY},
              {PathCmd::LineTo, xL, botY},
              {PathCmd::LineTo, xR, botY}};
    } else {
      cmds = {{PathCmd::MoveTo, xR, topY},
              {PathCmd::LineTo, xL, topY},
              {PathCmd::LineTo, xL, botY}};
    }
    addStroke(std::move(cmds));
    b.width = w;
  } else if (delim == "]" || delim == "⌋" || delim == "⌉") {
    double w = std::clamp(0.32 * fontSize + 0.04 * h, 5.5, 11.0);
    std::vector<PathCmd> cmds;
    double xL = 1.5;
    double xR = w - 2.0;
    if (delim == "]") {
      cmds = {{PathCmd::MoveTo, xL, topY},
              {PathCmd::LineTo, xR, topY},
              {PathCmd::LineTo, xR, botY},
              {PathCmd::LineTo, xL, botY}};
    } else if (delim == "⌋") {
      cmds = {{PathCmd::MoveTo, xR, topY},
              {PathCmd::LineTo, xR, botY},
              {PathCmd::LineTo, xL, botY}};
    } else {
      cmds = {{PathCmd::MoveTo, xL, topY},
              {PathCmd::LineTo, xR, topY},
              {PathCmd::LineTo, xR, botY}};
    }
    addStroke(std::move(cmds));
    b.width = w;
  } else if (delim == "(") {
    double w = std::clamp(0.30 * fontSize + 0.05 * h, 6.0, 13.0);
    double xR = w - 1.5;
    double xL = 2.0;
    addStroke({{PathCmd::MoveTo, xR, topY},
               {PathCmd::CurveTo, xL, topY + 0.25 * h, xL, botY - 0.25 * h, xR,
                botY}});
    b.width = w;
  } else if (delim == ")") {
    double w = std::clamp(0.30 * fontSize + 0.05 * h, 6.0, 13.0);
    double xL = 1.5;
    double xR = w - 2.0;
    addStroke({{PathCmd::MoveTo, xL, topY},
               {PathCmd::CurveTo, xR, topY + 0.25 * h, xR, botY - 0.25 * h, xL,
                botY}});
    b.width = w;
  } else if (delim == "{") {
    double w = std::clamp(0.36 * fontSize + 0.06 * h, 7.5, 15.0);
    double xR = w - 1.5;
    double xM = w * 0.52;
    double xL = 1.5;
    double tip = std::min(6.5, h * 0.16);
    addStroke({{PathCmd::MoveTo, xR, topY},
               {PathCmd::CurveTo, xM, topY, xM, topY + tip, xM, yMid - tip},
               {PathCmd::CurveTo, xM, yMid - tip * 0.2, xL, yMid, xL, yMid},
               {PathCmd::CurveTo, xL, yMid, xM, yMid + tip * 0.2, xM,
                yMid + tip},
               {PathCmd::CurveTo, xM, botY - tip, xM, botY, xR, botY}});
    b.width = w;
  } else if (delim == "}") {
    double w = std::clamp(0.36 * fontSize + 0.06 * h, 7.5, 15.0);
    double xL = 1.5;
    double xM = w * 0.48;
    double xR = w - 1.5;
    double tip = std::min(6.5, h * 0.16);
    addStroke({{PathCmd::MoveTo, xL, topY},
               {PathCmd::CurveTo, xM, topY, xM, topY + tip, xM, yMid - tip},
               {PathCmd::CurveTo, xM, yMid - tip * 0.2, xR, yMid, xR, yMid},
               {PathCmd::CurveTo, xR, yMid, xM, yMid + tip * 0.2, xM,
                yMid + tip},
               {PathCmd::CurveTo, xM, botY - tip, xM, botY, xL, botY}});
    b.width = w;
  } else if (delim == "⟨") {
    double w = std::clamp(0.32 * fontSize + 0.06 * h, 6.5, 14.0);
    addStroke({{PathCmd::MoveTo, w - 1.5, topY},
               {PathCmd::LineTo, 2.0, yMid},
               {PathCmd::LineTo, w - 1.5, botY}});
    b.width = w;
  } else if (delim == "⟩") {
    double w = std::clamp(0.32 * fontSize + 0.06 * h, 6.5, 14.0);
    addStroke({{PathCmd::MoveTo, 1.5, topY},
               {PathCmd::LineTo, w - 2.0, yMid},
               {PathCmd::LineTo, 1.5, botY}});
    b.width = w;
  } else {
    return measureTextBox(delim, FontStyle::Roman, fontSize, mc);
  }
  return b;
}

double pairSpacing(MathClass prev, MathClass next, double fontSize) {
  if (prev == MathClass::Open || next == MathClass::Close ||
      next == MathClass::Punct)
    return 0.0;
  if (prev == MathClass::Rel || next == MathClass::Rel)
    return 0.28 * fontSize;
  if (prev == MathClass::Bin || next == MathClass::Bin)
    return 0.22 * fontSize;
  if (prev == MathClass::Punct)
    return 0.16 * fontSize;
  if (prev == MathClass::Op &&
      (next == MathClass::Ord || next == MathClass::Op))
    return 0.16 * fontSize;
  return 0.0;
}

Box layoutNode(const AstNode *node, const LayoutEnv &env) {
  if (!node)
    return {};

  switch (node->kind) {
  case AstNode::Atom: {
    double useFs = env.fontSize;
    if (node->bigOp)
      useFs *= env.displayStyle ? 1.52 : 1.15;
    Box b = measureTextBox(node->text, node->fstyle, useFs, node->mclass);
    if (node->bigOp && b.empty == false) {
      // Vertically center large big-ops on the math axis
      double halfH = 0.5 * (b.inkAscent + b.inkDescent);
      double curMid = 0.5 * (-b.inkAscent + b.inkDescent);
      double targetMid = -env.axisH();
      double dy = targetMid - curMid;
      for (auto &t : b.texts)
        t.y += dy;
      b.ascent = halfH + env.axisH() + 0.1 * env.fontSize;
      b.descent = std::max(0.2 * env.fontSize, halfH - env.axisH() + 0.1 * env.fontSize);
      b.inkAscent = halfH + env.axisH();
      b.inkDescent = std::max(0.0, halfH - env.axisH());
    }
    return b;
  }

  case AstNode::Space: {
    Box b;
    b.width = std::max(0.0, node->emWidth * env.fontSize);
    b.empty = (node->emWidth == 0.0);
    return b;
  }

  case AstNode::StyleSwitch:
    return {};

  case AstNode::Row: {
    LayoutEnv curEnv = env;
    Box row;
    bool hasAny = false;
    MathClass prevClass = MathClass::Open;
    for (size_t i = 0; i < node->children.size(); ++i) {
      const AstNode *ch = node->children[i].get();
      if (!ch)
        continue;
      if (ch->kind == AstNode::StyleSwitch) {
        if (ch->styleMode == 0) {
          curEnv.displayStyle = true;
          curEnv.fontSize = env.fontSize;
        } else if (ch->styleMode == 1) {
          curEnv.displayStyle = false;
          curEnv.fontSize = env.fontSize;
        } else if (ch->styleMode == 2) {
          curEnv.displayStyle = false;
          curEnv.fontSize = std::max(8.5, env.fontSize * 0.72);
        } else {
          curEnv.displayStyle = false;
          curEnv.fontSize = std::max(8.0, env.fontSize * 0.58);
        }
        continue;
      }
      if (ch->kind == AstNode::Space) {
        row.width = std::max(0.0, row.width + ch->emWidth * curEnv.fontSize);
        row.empty = false;
        continue;
      }

      Box cb = layoutNode(ch, curEnv);
      if (cb.empty)
        continue;

      // Unary +/- detection at start of row or after Open/Bin/Rel/Punct
      bool unaryBin =
          (cb.firstClass == MathClass::Bin) &&
          (!hasAny || prevClass == MathClass::Open ||
           prevClass == MathClass::Bin || prevClass == MathClass::Rel ||
           prevClass == MathClass::Punct);
      MathClass effFirst = unaryBin ? MathClass::Ord : cb.firstClass;
      MathClass effLast = unaryBin ? MathClass::Ord : cb.lastClass;

      double sp = hasAny ? pairSpacing(prevClass, effFirst, curEnv.fontSize)
                         : 0.0;
      row.width += sp;
      double xPos = row.width;
      row.width += cb.width;
      row.ascent = std::max(row.ascent, cb.ascent);
      row.descent = std::max(row.descent, cb.descent);
      row.inkAscent = std::max(row.inkAscent, cb.inkAscent);
      row.inkDescent = std::max(row.inkDescent, cb.inkDescent);
      row.italicCorr = cb.italicCorr;
      if (!hasAny) {
        row.firstClass = effFirst;
        hasAny = true;
      }
      row.lastClass = effLast;
      prevClass = effLast;
      row.appendOffset(std::move(cb), xPos, 0.0);
    }
    return row;
  }

  case AstNode::Frac: {
    LayoutEnv childEnv = env.childFraction();
    if (node->fracStyle == 1)
      childEnv.fontSize = env.fontSize * 0.92;
    else if (node->fracStyle == 2)
      childEnv.fontSize = std::max(8.5, env.fontSize * 0.68);

    Box nb = layoutNode(node->num.get(), childEnv);
    Box db = layoutNode(node->den.get(), childEnv);
    double innerW = std::max({nb.width, db.width, 0.6 * env.fontSize});
    double padX = 3.0;
    double fracW = innerW + padX * 2.0;
    double ruleH = node->hasBar ? std::max(1.0, 0.068 * env.fontSize) : 0.0;
    double gapNum = (node->hasBar ? 0.16 : 0.22) * env.fontSize;
    double gapDen = (node->hasBar ? 0.18 : 0.24) * env.fontSize;

    double axis = env.axisH();
    double ruleTopY = -axis - 0.5 * ruleH;
    double numBaseY = ruleTopY - gapNum - nb.descent;
    double denBaseY = ruleTopY + ruleH + gapDen + db.ascent;

    Box b;
    b.firstClass = b.lastClass = MathClass::Ord;
    b.width = fracW;
    b.ascent = std::max(0.75 * env.fontSize, -(numBaseY - nb.ascent) + 1.0);
    b.descent = std::max(0.25 * env.fontSize, (denBaseY + db.descent) + 1.0);
    b.inkAscent = b.ascent;
    b.inkDescent = b.descent;
    b.empty = false;

    double numX = (fracW - nb.width) * 0.5;
    double denX = (fracW - db.width) * 0.5;
    b.appendOffset(std::move(nb), numX, numBaseY);
    b.appendOffset(std::move(db), denX, denBaseY);
    if (node->hasBar)
      b.rules.push_back({1.0, ruleTopY, fracW - 2.0, ruleH});

    if (node->hasParens) {
      double pad = 0.08 * env.fontSize;
      Box lb = makeStretchyDelim("(", -b.ascent - pad, b.descent + pad,
                                 env.fontSize, MathClass::Open);
      Box rb = makeStretchyDelim(")", -b.ascent - pad, b.descent + pad,
                                 env.fontSize, MathClass::Close);
      Box out;
      out.firstClass = MathClass::Open;
      out.lastClass = MathClass::Close;
      out.width = lb.width + b.width + rb.width;
      out.ascent = std::max({b.ascent, lb.ascent, rb.ascent});
      out.descent = std::max({b.descent, lb.descent, rb.descent});
      out.inkAscent = out.ascent;
      out.inkDescent = out.descent;
      double lw = lb.width;
      double bw = b.width;
      out.appendOffset(std::move(lb), 0.0, 0.0);
      out.appendOffset(std::move(b), lw, 0.0);
      out.appendOffset(std::move(rb), lw + bw, 0.0);
      return out;
    }
    return b;
  }

  case AstNode::Sqrt: {
    Box rb = layoutNode(node->rad.get(), env);
    double contentW = std::max(rb.width, 0.5 * env.fontSize);
    double radAsc = std::max(0.75 * env.fontSize, rb.inkAscent);
    double radDesc = std::max(0.15 * env.fontSize, rb.inkDescent);
    double lw = std::max(1.15, 0.068 * env.fontSize);
    double padTop = std::max(2.5, 0.22 * env.fontSize);
    double topY = -radAsc - padTop;
    double botY = radDesc + 0.06 * env.fontSize;
    double hookW = std::clamp(0.46 * env.fontSize + 0.08 * (botY - topY), 7.5,
                              15.0);
    double padR = 2.5;

    double idxW = 0.0;
    Box idxBox;
    if (node->index) {
      LayoutEnv iEnv = env.childScript();
      iEnv.fontSize = std::max(8.0, iEnv.fontSize * 0.85);
      idxBox = layoutNode(node->index.get(), iEnv);
      if (!idxBox.empty)
        idxW = std::max(0.0, idxBox.width - hookW * 0.45);
    }

    double x0 = idxW;
    double bodyStartX = x0 + hookW + 2.0;
    double totalW = bodyStartX + contentW + padR;

    Box out;
    out.firstClass = out.lastClass = MathClass::Ord;
    out.width = totalW;
    out.ascent = std::max(rb.ascent, -topY + lw);
    out.descent = std::max(rb.descent, botY + lw);
    if (!idxBox.empty) {
      double idxBaseY = 0.5 * (topY + botY) - 0.15 * env.fontSize;
      out.ascent = std::max(out.ascent, -(idxBaseY - idxBox.ascent));
      out.appendOffset(std::move(idxBox), 0.0, idxBaseY);
    }
    out.inkAscent = out.ascent;
    out.inkDescent = out.descent;
    out.empty = false;

    double midY = 0.5 * (topY + botY);
    PathOp op;
    op.stroke = true;
    op.lineWidth = lw;
    op.roundCap = true;
    op.cmds = {
        {PathCmd::MoveTo, x0 + 0.5, midY + 0.05 * (botY - topY)},
        {PathCmd::LineTo, x0 + hookW * 0.28, midY},
        {PathCmd::LineTo, x0 + hookW * 0.56, botY},
        {PathCmd::LineTo, x0 + hookW, topY + lw * 0.5},
        {PathCmd::LineTo, totalW - 0.5, topY + lw * 0.5},
    };
    out.paths.push_back(std::move(op));
    out.appendOffset(std::move(rb), bodyStartX, 0.0);
    return out;
  }

  case AstNode::Script: {
    Box bb = layoutNode(node->base.get(), env);
    if (bb.empty) {
      bb = measureTextBox(" ", FontStyle::Roman, env.fontSize, MathClass::Ord);
    }

    bool aboveBelow = false;
    if (node->base && node->base->kind == AstNode::Atom) {
      int8_t hint = node->base->limitsHint;
      if (hint > 0 && env.displayStyle)
        aboveBelow = true;
      else if (node->base->limitsHint == 1 &&
               (node->base->text == "lim" || node->base->text == "max" ||
                node->base->text == "min" || node->base->text == "sup" ||
                node->base->text == "inf") &&
               env.displayStyle)
        aboveBelow = true;
    }

    LayoutEnv scEnv = env.childScript();
    Box supB = node->sup ? layoutNode(node->sup.get(), scEnv) : Box{};
    Box subB = node->sub ? layoutNode(node->sub.get(), scEnv) : Box{};

    Box out;
    out.firstClass = bb.firstClass;
    out.lastClass = bb.lastClass;
    out.empty = false;

    if (aboveBelow) {
      double w = std::max({bb.width, supB.width, subB.width});
      double gap = 0.14 * env.fontSize;
      out.width = w;
      out.ascent = bb.ascent;
      out.descent = bb.descent;
      if (!supB.empty) {
        double supBaseY = -bb.inkAscent - gap - supB.descent;
        out.ascent = std::max(out.ascent, -(supBaseY - supB.ascent));
        out.appendOffset(std::move(supB), (w - supB.width) * 0.5, supBaseY);
      }
      if (!subB.empty) {
        double subBaseY = bb.inkDescent + gap + subB.ascent;
        out.descent = std::max(out.descent, subBaseY + subB.descent);
        out.appendOffset(std::move(subB), (w - subB.width) * 0.5, subBaseY);
      }
      out.inkAscent = out.ascent;
      out.inkDescent = out.descent;
      out.appendOffset(std::move(bb), (w - bb.width) * 0.5, 0.0);
      return out;
    }

    // Standard side superscript / subscript stacked horizontally
    double baseW = bb.width;
    double supX = baseW + bb.italicCorr;
    double subX = baseW;
    double supBaseY =
        -std::max(bb.inkAscent - 0.35 * scEnv.fontSize, 0.42 * env.fontSize);
    double subBaseY =
        std::max(bb.inkDescent + 0.18 * scEnv.fontSize, 0.25 * env.fontSize);

    if (!supB.empty && !subB.empty) {
      double supBot = supBaseY + supB.inkDescent;
      double subTop = subBaseY - subB.inkAscent;
      double minGap = 0.12 * env.fontSize;
      if (subTop - supBot < minGap) {
        double fix = 0.5 * (minGap - (subTop - supBot));
        supBaseY -= fix;
        subBaseY += fix;
      }
    }

    double scRight = baseW;
    if (!supB.empty)
      scRight = std::max(scRight, supX + supB.width);
    if (!subB.empty)
      scRight = std::max(scRight, subX + subB.width);

    out.width = scRight + 1.0;
    out.ascent = bb.ascent;
    out.descent = bb.descent;
    if (!supB.empty) {
      out.ascent = std::max(out.ascent, -(supBaseY - supB.ascent));
      out.appendOffset(std::move(supB), supX, supBaseY);
    }
    if (!subB.empty) {
      out.descent = std::max(out.descent, subBaseY + subB.descent);
      out.appendOffset(std::move(subB), subX, subBaseY);
    }
    out.inkAscent = out.ascent;
    out.inkDescent = out.descent;
    out.appendOffset(std::move(bb), 0.0, 0.0);
    return out;
  }

  case AstNode::Delim: {
    if (node->fixedScale > 0.0) {
      double h = env.fontSize * node->fixedScale;
      double mid = -env.axisH();
      return makeStretchyDelim(node->leftDelim, mid - 0.55 * h,
                               mid + 0.45 * h, env.fontSize, MathClass::Open);
    }

    Box body = layoutNode(node->body.get(), env);
    double pad = 0.10 * env.fontSize;
    double topY = std::min(-0.72 * env.fontSize, -body.ascent) - pad;
    double botY = std::max(0.22 * env.fontSize, body.descent) + pad;
    // Symmetrize around math axis so delimiters look balanced
    double axis = env.axisH();
    double span = std::max(-topY - axis, botY + axis);
    topY = -axis - span;
    botY = -axis + span;

    Box lb = makeStretchyDelim(node->leftDelim, topY, botY, env.fontSize,
                               MathClass::Open);
    Box rb = makeStretchyDelim(node->rightDelim, topY, botY, env.fontSize,
                               MathClass::Close);
    Box out;
    out.firstClass = MathClass::Open;
    out.lastClass = MathClass::Close;
    out.width = lb.width + body.width + rb.width;
    out.ascent = std::max({body.ascent, lb.ascent, rb.ascent});
    out.descent = std::max({body.descent, lb.descent, rb.descent});
    out.inkAscent = out.ascent;
    out.inkDescent = out.descent;
    out.empty = false;
    double lw = lb.width;
    double bw = body.width;
    out.appendOffset(std::move(lb), 0.0, 0.0);
    out.appendOffset(std::move(body), lw, 0.0);
    out.appendOffset(std::move(rb), lw + bw, 0.0);
    return out;
  }

  case AstNode::Accent: {
    Box bb = layoutNode(node->base.get(), env);
    double w = std::max(bb.width, 0.45 * env.fontSize);
    double lw = std::max(1.1, 0.065 * env.fontSize);
    double top = -bb.inkAscent - 0.16 * env.fontSize;
    double bot = bb.inkDescent + 0.16 * env.fontSize;

    Box out;
    out.firstClass = bb.firstClass;
    out.lastClass = bb.lastClass;
    out.width = w;
    out.ascent = bb.ascent;
    out.descent = bb.descent;
    out.empty = false;

    double pad = std::min(1.5, w * 0.1);
    double xL = pad;
    double xR = w - pad;
    double xM = w * 0.5;
    double accH = std::clamp(0.24 * env.fontSize, 2.5, 5.5);

    auto pushStroke = [&](std::vector<PathCmd> cmds, bool fill = false) {
      PathOp op;
      op.cmds = std::move(cmds);
      op.stroke = !fill;
      op.lineWidth = lw;
      op.roundCap = true;
      out.paths.push_back(std::move(op));
    };

    switch (node->accentKind) {
    case AccentKind::Bar:
    case AccentKind::Overline:
      out.rules.push_back({xL, top - lw, xR - xL, lw});
      out.ascent = std::max(out.ascent, -(top - lw) + 1.5);
      break;
    case AccentKind::Underline:
      out.rules.push_back({xL, bot, xR - xL, lw});
      out.descent = std::max(out.descent, bot + lw + 1.5);
      break;
    case AccentKind::Vec:
    case AccentKind::RightArrow: {
      double y = top - accH * 0.45;
      double ah = std::max(2.6, 0.18 * env.fontSize);
      pushStroke({{PathCmd::MoveTo, xL, y}, {PathCmd::LineTo, xR, y}});
      pushStroke({{PathCmd::MoveTo, xR - ah, y - ah * 0.65},
                  {PathCmd::LineTo, xR, y},
                  {PathCmd::LineTo, xR - ah, y + ah * 0.65}});
      out.ascent = std::max(out.ascent, -(y - ah) + 1.5);
      break;
    }
    case AccentKind::Hat:
    case AccentKind::WideHat: {
      double yB = top;
      double yT = top - accH;
      double hw = (node->accentKind == AccentKind::Hat)
                      ? std::min(0.45 * env.fontSize, (xR - xL) * 0.5)
                      : (xR - xL) * 0.5;
      pushStroke({{PathCmd::MoveTo, xM - hw, yB},
                  {PathCmd::LineTo, xM, yT},
                  {PathCmd::LineTo, xM + hw, yB}});
      out.ascent = std::max(out.ascent, -yT + 1.5);
      break;
    }
    case AccentKind::Tilde:
    case AccentKind::WideTilde: {
      double y = top - accH * 0.5;
      double hw = (node->accentKind == AccentKind::Tilde)
                      ? std::min(0.42 * env.fontSize, (xR - xL) * 0.5)
                      : (xR - xL) * 0.5;
      double amp = accH * 0.55;
      pushStroke({{PathCmd::MoveTo, xM - hw, y + amp * 0.4},
                  {PathCmd::CurveTo, xM - hw * 0.35, y - amp * 1.1,
                   xM + hw * 0.35, y + amp * 1.1, xM + hw, y - amp * 0.4}});
      out.ascent = std::max(out.ascent, -(y - amp) + 1.5);
      break;
    }
    case AccentKind::Dot: {
      double r = std::max(1.2, 0.075 * env.fontSize);
      double cy = top - r * 1.3;
      out.rules.push_back({xM - r, cy - r, r * 2.0, r * 2.0});
      out.ascent = std::max(out.ascent, -(cy - r) + 1.5);
      break;
    }
    case AccentKind::DDot: {
      double r = std::max(1.1, 0.07 * env.fontSize);
      double cy = top - r * 1.3;
      double sep = std::max(2.2, 0.12 * env.fontSize);
      out.rules.push_back({xM - sep - r, cy - r, r * 2.0, r * 2.0});
      out.rules.push_back({xM + sep - r, cy - r, r * 2.0, r * 2.0});
      out.ascent = std::max(out.ascent, -(cy - r) + 1.5);
      break;
    }
    case AccentKind::OverBrace: {
      double yB = top;
      double yM = top - accH * 0.55;
      double yT = top - accH * 1.1;
      pushStroke({{PathCmd::MoveTo, xL, yB},
                  {PathCmd::LineTo, xM - 3.0, yM},
                  {PathCmd::LineTo, xM, yT},
                  {PathCmd::LineTo, xM + 3.0, yM},
                  {PathCmd::LineTo, xR, yB}});
      out.ascent = std::max(out.ascent, -yT + 1.5);
      break;
    }
    case AccentKind::UnderBrace: {
      double yT = bot;
      double yM = bot + accH * 0.55;
      double yB = bot + accH * 1.1;
      pushStroke({{PathCmd::MoveTo, xL, yT},
                  {PathCmd::LineTo, xM - 3.0, yM},
                  {PathCmd::LineTo, xM, yB},
                  {PathCmd::LineTo, xM + 3.0, yM},
                  {PathCmd::LineTo, xR, yT}});
      out.descent = std::max(out.descent, yB + 1.5);
      break;
    }
    }

    out.inkAscent = out.ascent;
    out.inkDescent = out.descent;
    out.appendOffset(std::move(bb), (w - bb.width) * 0.5, 0.0);
    return out;
  }

  case AstNode::Matrix: {
    if (node->rows.empty())
      return {};

    LayoutEnv cellEnv = env;
    if (node->smallMatrix)
      cellEnv.fontSize = std::max(8.5, env.fontSize * 0.76);
    else if (!node->isAlignEnv)
      cellEnv.displayStyle = false;

    size_t numRows = node->rows.size();
    size_t numCols = 0;
    for (const auto &r : node->rows)
      numCols = std::max(numCols, r.size());
    if (numCols == 0)
      return {};

    std::vector<std::vector<Box>> grid(numRows);
    std::vector<double> colW(numCols, 0.0);
    std::vector<double> rowAsc(numRows, 0.7 * cellEnv.fontSize);
    std::vector<double> rowDesc(numRows, 0.25 * cellEnv.fontSize);

    for (size_t r = 0; r < numRows; ++r) {
      grid[r].resize(numCols);
      for (size_t c = 0; c < node->rows[r].size(); ++c) {
        grid[r][c] = layoutNode(node->rows[r][c].get(), cellEnv);
        colW[c] = std::max(colW[c], grid[r][c].width);
        rowAsc[r] = std::max(rowAsc[r], grid[r][c].ascent);
        rowDesc[r] = std::max(rowDesc[r], grid[r][c].descent);
      }
    }

    double colGap = node->isAlignEnv ? (0.35 * env.fontSize)
                                     : (node->smallMatrix ? 0.5 * env.fontSize
                                                          : 0.72 * env.fontSize);
    double rowGap =
        node->smallMatrix ? (0.28 * env.fontSize) : (0.42 * env.fontSize);

    double totalW = 0.0;
    for (size_t c = 0; c < numCols; ++c) {
      totalW += colW[c];
      if (c + 1 < numCols)
        totalW += colGap;
    }

    double totalH = 0.0;
    for (size_t r = 0; r < numRows; ++r) {
      totalH += rowAsc[r] + rowDesc[r];
      if (r + 1 < numRows)
        totalH += rowGap;
    }

    // Center matrix vertically on math axis
    double topY = -env.axisH() - 0.5 * totalH;
    double botY = -env.axisH() + 0.5 * totalH;

    Box body;
    body.width = totalW;
    body.ascent = std::max(0.7 * env.fontSize, -topY);
    body.descent = std::max(0.2 * env.fontSize, botY);
    body.inkAscent = body.ascent;
    body.inkDescent = body.descent;
    body.empty = false;

    double curY = topY;
    for (size_t r = 0; r < numRows; ++r) {
      double baseY = curY + rowAsc[r];
      double curX = 0.0;
      for (size_t c = 0; c < numCols; ++c) {
        Box &cb = grid[r][c];
        AstNode::Align al =
            (c < node->colAligns.size()) ? node->colAligns[c] : AstNode::Center;
        double dx = 0.0;
        if (al == AstNode::Center)
          dx = (colW[c] - cb.width) * 0.5;
        else if (al == AstNode::Right)
          dx = colW[c] - cb.width;
        body.appendOffset(std::move(cb), curX + dx, baseY);
        curX += colW[c] + colGap;
      }
      curY += rowAsc[r] + rowDesc[r] + rowGap;
    }

    if (node->leftDelim.empty() && node->rightDelim.empty())
      return body;

    double dPad = 0.08 * env.fontSize;
    Box lb = makeStretchyDelim(node->leftDelim, topY - dPad, botY + dPad,
                               env.fontSize, MathClass::Open);
    Box rb = makeStretchyDelim(node->rightDelim, topY - dPad, botY + dPad,
                               env.fontSize, MathClass::Close);
    Box out;
    out.firstClass = MathClass::Open;
    out.lastClass = MathClass::Close;
    out.width = lb.width + body.width + rb.width;
    out.ascent = std::max({body.ascent, lb.ascent, rb.ascent});
    out.descent = std::max({body.descent, lb.descent, rb.descent});
    out.inkAscent = out.ascent;
    out.inkDescent = out.descent;
    out.empty = false;
    double lw = lb.width;
    double bw = body.width;
    out.appendOffset(std::move(lb), 0.0, 0.0);
    out.appendOffset(std::move(body), lw, 0.0);
    out.appendOffset(std::move(rb), lw + bw, 0.0);
    return out;
  }
  }
  return {};
}

} // namespace

// =========================================================================
// Public Entry Points
// =========================================================================

std::shared_ptr<MathLayout> layoutLatexMath(const std::string &tex,
                                            double fontSizePx,
                                            bool displayMode,
                                            double maxWidth) {
  auto ml = std::make_shared<MathLayout>();
  ml->impl = std::make_shared<MathLayout::Impl>();

  double fs = std::clamp(fontSizePx, 9.0, 42.0);
  if (tex.empty()) {
    ml->ascent = 0.72 * fs;
    ml->descent = 0.22 * fs;
    return ml;
  }

  auto toks = tokenizeTeX(tex);
  TeXParser parser(tex, toks);
  auto ast = parser.parseAll();

  LayoutEnv env;
  env.fontSize = fs;
  env.displayStyle = displayMode;
  env.scriptDepth = 0;

  Box box = layoutNode(ast.get(), env);
  double rawW = std::max(box.width + box.italicCorr, 1.0);
  double rawAsc = std::max(box.ascent, 0.72 * fs);
  double rawDesc = std::max(box.descent, 0.20 * fs);

  ml->impl->texts = std::move(box.texts);
  box.texts.clear();
  ml->impl->rules = std::move(box.rules);
  ml->impl->paths = std::move(box.paths);

  double sc = 1.0;
  if (maxWidth > 20.0 && rawW > maxWidth) {
    sc = std::max(0.25, maxWidth / rawW);
  }
  ml->scale = sc;
  ml->width = rawW * sc;
  ml->ascent = rawAsc * sc;
  ml->descent = rawDesc * sc;
  return ml;
}

void drawMathLayout(cairo_t *cr, const MathLayout &ml, double x,
                    double baselineY, const Color &color) {
  if (!cr || !ml.impl || color.a <= 0.002)
    return;

  cairo_save(cr);
  cairo_translate(cr, x, baselineY);
  if (ml.scale < 0.999)
    cairo_scale(cr, ml.scale, ml.scale);

  setColor(cr, color);

  for (const auto &t : ml.impl->texts) {
    if (!t.layout)
      continue;
    cairo_move_to(cr, t.x, t.y);
    pango_cairo_show_layout(cr, t.layout);
  }

  for (const auto &r : ml.impl->rules) {
    if (r.w > 0.0 && r.h > 0.0) {
      cairo_rectangle(cr, r.x, r.y, r.w, r.h);
      cairo_fill(cr);
    }
  }

  for (const auto &p : ml.impl->paths) {
    if (p.cmds.empty())
      continue;
    cairo_new_path(cr);
    for (const auto &c : p.cmds) {
      switch (c.kind) {
      case PathCmd::MoveTo:
        cairo_move_to(cr, c.x1, c.y1);
        break;
      case PathCmd::LineTo:
        cairo_line_to(cr, c.x1, c.y1);
        break;
      case PathCmd::CurveTo:
        cairo_curve_to(cr, c.x1, c.y1, c.x2, c.y2, c.x3, c.y3);
        break;
      case PathCmd::Close:
        cairo_close_path(cr);
        break;
      }
    }
    if (p.stroke) {
      cairo_set_line_width(cr, p.lineWidth);
      cairo_set_line_cap(
          cr, p.roundCap ? CAIRO_LINE_CAP_ROUND : CAIRO_LINE_CAP_BUTT);
      cairo_set_line_join(
          cr, p.roundCap ? CAIRO_LINE_JOIN_ROUND : CAIRO_LINE_JOIN_MITER);
      cairo_stroke(cr);
    } else {
      cairo_fill(cr);
    }
  }

  cairo_restore(cr);
}

std::string latexInlineToFallbackMarkup(const std::string &tex) {
  auto toks = tokenizeTeX(tex);
  std::string out;
  out.reserve(tex.size() + 16);

  size_t i = 0;
  auto readGroupText = [&](auto &self, size_t &idx) -> std::string {
    if (idx >= toks.size() || toks[idx].kind == Token::Eof)
      return "";
    if (toks[idx].kind == Token::LBrace) {
      ++idx;
      std::string inner;
      while (idx < toks.size() && toks[idx].kind != Token::Eof &&
             toks[idx].kind != Token::RBrace) {
        if (toks[idx].kind == Token::Cmd) {
          std::string cmd = toks[idx].text;
          ++idx;
          if (cmd == "frac" || cmd == "dfrac" || cmd == "tfrac") {
            std::string a = self(self, idx);
            std::string b = self(self, idx);
            inner += "(" + a + ")/(" + b + ")";
          } else if (cmd == "text" || cmd == "mathrm" || cmd == "mathbf") {
            inner += self(self, idx);
          } else if (const SymbolEntry *sym = lookupSymbol(cmd)) {
            inner += sym->utf8;
          } else if (cmd == ",") {
            inner += " ";
          }
        } else if (toks[idx].kind == Token::Char) {
          inner += (toks[idx].text == "-") ? "−" : toks[idx].text;
          ++idx;
        } else {
          ++idx;
        }
      }
      if (idx < toks.size() && toks[idx].kind == Token::RBrace)
        ++idx;
      return inner;
    }
    if (toks[idx].kind == Token::Cmd) {
      std::string cmd = toks[idx].text;
      ++idx;
      if (const SymbolEntry *sym = lookupSymbol(cmd))
        return sym->utf8;
      return cmd;
    }
    std::string r = toks[idx].text;
    ++idx;
    return r;
  };

  while (i < toks.size() && toks[i].kind != Token::Eof) {
    const Token &t = toks[i];
    if (t.kind == Token::Caret) {
      ++i;
      out += "<sup>" + escapePangoMarkup(readGroupText(readGroupText, i)) +
             "</sup>";
      continue;
    }
    if (t.kind == Token::Underscore) {
      ++i;
      out += "<sub>" + escapePangoMarkup(readGroupText(readGroupText, i)) +
             "</sub>";
      continue;
    }
    if (t.kind == Token::Prime) {
      ++i;
      out += "′";
      continue;
    }
    if (t.kind == Token::Cmd) {
      std::string cmd = t.text;
      ++i;
      if (cmd == "frac" || cmd == "dfrac" || cmd == "tfrac") {
        std::string num = readGroupText(readGroupText, i);
        std::string den = readGroupText(readGroupText, i);
        out += escapePangoMarkup(num + "/" + den);
      } else if (cmd == "sqrt") {
        out += "√(" + escapePangoMarkup(readGroupText(readGroupText, i)) + ")";
      } else if (cmd == "text" || cmd == "textrm" || cmd == "textbf" ||
                 cmd == "mathrm" || cmd == "mathbf") {
        out += escapePangoMarkup(readGroupText(readGroupText, i));
      } else if (cmd == "left" || cmd == "right") {
        if (i < toks.size() && toks[i].kind == Token::Char) {
          out += escapePangoMarkup(toks[i].text);
          ++i;
        }
      } else if (cmd == "," || cmd == ";" || cmd == ":" || cmd == " " ||
                 cmd == "quad") {
        out += " ";
      } else if (const SymbolEntry *sym = lookupSymbol(cmd)) {
        out += escapePangoMarkup(sym->utf8);
      } else {
        out += escapePangoMarkup(cmd);
      }
      continue;
    }
    if (t.kind == Token::Char) {
      out += escapePangoMarkup(t.text == "-" ? "−" : t.text);
    }
    ++i;
  }
  return out;
}

void clearLatexMathCaches() {
  for (auto &kv : gMathFontCache) {
    if (kv.second)
      pango_font_description_free(kv.second);
  }
  gMathFontCache.clear();
  if (gMathPangoCtx) {
    g_object_unref(gMathPangoCtx);
    gMathPangoCtx = nullptr;
  }
}

} // namespace lui

#include <logical-ui/Draw.hpp>
#include <logical-ui/Markdown.hpp>

#include "Internal.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>

namespace lui {

namespace {

inline bool isAsciiWordChar(unsigned char c) {
  return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
         (c >= '0' && c <= '9');
}

inline void appendEscapedChar(std::string &out, char ch) {
  switch (ch) {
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
    out.push_back(ch);
    break;
  }
}

size_t findBalancedBracketClose(const std::string &s, size_t openPos) {
  size_t n = s.size();
  int depth = 0;
  for (size_t k = openPos; k < n; ++k) {
    char c = s[k];
    if (c == '\\' && k + 1 < n) {
      ++k;
      continue;
    }
    if (c == '[')
      ++depth;
    else if (c == ']') {
      --depth;
      if (depth == 0)
        return k;
    } else if (c == '\n' || c == '\r') {
      return std::string::npos;
    }
  }
  return std::string::npos;
}

size_t findBalancedParenClose(const std::string &s, size_t openPos) {
  size_t n = s.size();
  int depth = 0;
  for (size_t k = openPos; k < n; ++k) {
    char c = s[k];
    if (c == '\\' && k + 1 < n) {
      ++k;
      continue;
    }
    if (c == '(')
      ++depth;
    else if (c == ')') {
      --depth;
      if (depth == 0)
        return k;
    } else if (c == '\n' || c == '\r') {
      return std::string::npos;
    }
  }
  return std::string::npos;
}

std::string formatInlineMarkdownRich(
    const std::string &line, const std::string &codeBgHex,
    const std::string &primaryHex, int depth = 0,
    std::vector<std::string> *outInlineMaths = nullptr) {
  std::string out;
  out.reserve(line.size() + 32);
  size_t i = 0;
  size_t n = line.size();
  while (i < n) {
    // Inline LaTeX \(...\)
    if (line[i] == '\\' && i + 1 < n && line[i + 1] == '(') {
      size_t k = i + 2;
      size_t end = std::string::npos;
      while (k + 1 < n) {
        if (line[k] == '\\' && line[k + 1] == ')') {
          end = k;
          break;
        }
        if (line[k] == '\\') {
          k += 2;
          continue;
        }
        ++k;
      }
      if (end != std::string::npos && end > i + 2) {
        std::string tex = line.substr(i + 2, end - (i + 2));
        if (outInlineMaths) {
          out += "\xEF\xBF\xBC";
          outInlineMaths->push_back(tex);
        } else {
          out += latexInlineToFallbackMarkup(tex);
        }
        i = end + 2;
        continue;
      }
    }

    // Inline $$...$$
    if (line[i] == '$' && i + 1 < n && line[i + 1] == '$') {
      size_t end = line.find("$$", i + 2);
      if (end != std::string::npos && end > i + 2) {
        std::string tex = line.substr(i + 2, end - (i + 2));
        if (outInlineMaths) {
          out += "\xEF\xBF\xBC";
          outInlineMaths->push_back(tex);
        } else {
          out += latexInlineToFallbackMarkup(tex);
        }
        i = end + 2;
        continue;
      }
    }

    // Inline $...$ with currency guards
    if (line[i] == '$') {
      bool prevEscOrDigit =
          (i > 0 && (line[i - 1] == '\\' ||
                     std::isdigit(static_cast<unsigned char>(line[i - 1]))));
      bool validOpen =
          !prevEscOrDigit && (i + 1 < n) && line[i + 1] != ' ' &&
          line[i + 1] != '\t' && line[i + 1] != '\n' && line[i + 1] != '\r' &&
          line[i + 1] != '$';
      if (validOpen) {
        size_t end = std::string::npos;
        for (size_t k = i + 1; k < n; ++k) {
          if (line[k] == '\n' || line[k] == '\r')
            break;
          if (line[k] == '\\' && k + 1 < n) {
            ++k;
            continue;
          }
          if (line[k] == '$' && k > i + 1) {
            char prev = line[k - 1];
            bool prevBlank =
                (prev == ' ' || prev == '\t' || prev == '\n' || prev == '\r');
            bool nextDigit =
                (k + 1 < n &&
                 std::isdigit(static_cast<unsigned char>(line[k + 1])));
            if (!prevBlank && !nextDigit) {
              end = k;
              break;
            }
          }
        }
        if (end != std::string::npos) {
          std::string tex = line.substr(i + 1, end - (i + 1));
          if (outInlineMaths) {
            out += "\xEF\xBF\xBC";
            outInlineMaths->push_back(tex);
          } else {
            out += latexInlineToFallbackMarkup(tex);
          }
          i = end + 1;
          continue;
        }
      }
    }

    // Backslash escape for markdown punctuation & currency \$
    if (line[i] == '\\' && i + 1 < n) {
      char nx = line[i + 1];
      if (nx == '\\' || nx == '*' || nx == '_' || nx == '`' || nx == '[' ||
          nx == ']' || nx == '~' || nx == '|' || nx == '#' || nx == '$') {
        appendEscapedChar(out, nx);
        i += 2;
        continue;
      }
    }

    // Inline code `...` or ``...``
    if (line[i] == '`') {
      size_t ticks = 1;
      if (i + 1 < n && line[i + 1] == '`')
        ticks = 2;
      std::string delim(ticks, '`');
      size_t end = line.find(delim, i + ticks);
      if (end != std::string::npos && end > i + ticks) {
        std::string inner = line.substr(i + ticks, end - (i + ticks));
        out += "<span font_family=\"monospace\" size=\"92%\" background=\"" +
               codeBgHex + "\" foreground=\"" + primaryHex + "\"> " +
               escapePangoMarkup(inner) + " </span>";
        i = end + ticks;
        continue;
      }
    }

    // Image ![alt](url)
    if (line[i] == '!' && i + 1 < n && line[i + 1] == '[' && depth < 4) {
      size_t closeBr = findBalancedBracketClose(line, i + 1);
      if (closeBr != std::string::npos && closeBr + 1 < n &&
          line[closeBr + 1] == '(') {
        size_t closePar = findBalancedParenClose(line, closeBr + 1);
        if (closePar != std::string::npos) {
          std::string alt = line.substr(i + 2, closeBr - (i + 2));
          if (!alt.empty()) {
            out += "<i>" +
                   formatInlineMarkdownRich(alt, codeBgHex, primaryHex,
                                            depth + 1, outInlineMaths) +
                   "</i>";
          }
          i = closePar + 1;
          continue;
        }
      }
    }

    // Link [text](url)
    if (line[i] == '[' && depth < 4) {
      size_t closeBr = findBalancedBracketClose(line, i);
      if (closeBr != std::string::npos && closeBr + 1 < n &&
          line[closeBr + 1] == '(') {
        size_t closePar = findBalancedParenClose(line, closeBr + 1);
        if (closePar != std::string::npos) {
          std::string label = line.substr(i + 1, closeBr - i - 1);
          if (!label.empty()) {
            out += "<span foreground=\"" + primaryHex +
                   "\" underline=\"single\">" +
                   formatInlineMarkdownRich(label, codeBgHex, primaryHex,
                                            depth + 1, outInlineMaths) +
                   "</span>";
          }
          i = closePar + 1;
          continue;
        }
      }
    }

    // Bold + Italic ***...***
    if (i + 2 < n && line[i] == '*' && line[i + 1] == '*' &&
        line[i + 2] == '*' && depth < 4) {
      size_t end = line.find("***", i + 3);
      if (end != std::string::npos && end > i + 3) {
        out += "<b><i>" +
               formatInlineMarkdownRich(line.substr(i + 3, end - i - 3),
                                        codeBgHex, primaryHex, depth + 1,
                                        outInlineMaths) +
               "</i></b>";
        i = end + 3;
        continue;
      }
    }

    // Bold **...**
    if (i + 1 < n && line[i] == '*' && line[i + 1] == '*' && depth < 4) {
      size_t end = line.find("**", i + 2);
      if (end != std::string::npos && end > i + 2) {
        out += "<b>" +
               formatInlineMarkdownRich(line.substr(i + 2, end - i - 2),
                                        codeBgHex, primaryHex, depth + 1,
                                        outInlineMaths) +
               "</b>";
        i = end + 2;
        continue;
      }
    }

    // Italic *...*
    if (line[i] == '*' && i + 1 < n && line[i + 1] != ' ' &&
        line[i + 1] != '*' && depth < 4) {
      size_t end = i + 1;
      bool found = false;
      while (end < n) {
        if (line[end] == '`') {
          size_t ce = line.find('`', end + 1);
          if (ce != std::string::npos) {
            end = ce + 1;
            continue;
          }
        }
        if (line[end] == '$' && end + 1 < n && line[end + 1] != ' ') {
          size_t me = line.find('$', end + 1);
          if (me != std::string::npos) {
            end = me + 1;
            continue;
          }
        }
        if (line[end] == '*' && (end + 1 >= n || line[end + 1] != '*') &&
            line[end - 1] != ' ') {
          found = true;
          break;
        }
        ++end;
      }
      if (found && end > i + 1) {
        out += "<i>" +
               formatInlineMarkdownRich(line.substr(i + 1, end - i - 1),
                                        codeBgHex, primaryHex, depth + 1,
                                        outInlineMaths) +
               "</i>";
        i = end + 1;
        continue;
      }
    }

    // Italic _..._ (respecting word boundaries)
    if (line[i] == '_' && i + 1 < n && line[i + 1] != ' ' &&
        line[i + 1] != '_' && depth < 4) {
      bool leftBoundary =
          (i == 0) || !isAsciiWordChar(static_cast<unsigned char>(line[i - 1]));
      if (leftBoundary) {
        size_t end = line.find('_', i + 1);
        while (end != std::string::npos) {
          bool rightBoundary =
              (end + 1 >= n) ||
              !isAsciiWordChar(static_cast<unsigned char>(line[end + 1]));
          if (rightBoundary && end > i + 1 && line[end - 1] != ' ') {
            break;
          }
          end = line.find('_', end + 1);
        }
        if (end != std::string::npos && end > i + 1) {
          out += "<i>" +
                 formatInlineMarkdownRich(line.substr(i + 1, end - i - 1),
                                          codeBgHex, primaryHex, depth + 1,
                                          outInlineMaths) +
                 "</i>";
          i = end + 1;
          continue;
        }
      }
    }

    // Strikethrough ~~...~~
    if (i + 1 < n && line[i] == '~' && line[i + 1] == '~' && depth < 4) {
      size_t end = line.find("~~", i + 2);
      if (end != std::string::npos && end > i + 2) {
        out += "<s>" +
               formatInlineMarkdownRich(line.substr(i + 2, end - i - 2),
                                        codeBgHex, primaryHex, depth + 1,
                                        outInlineMaths) +
               "</s>";
        i = end + 2;
        continue;
      }
    }

    appendEscapedChar(out, line[i]);
    ++i;
  }
  return out;
}

std::string trimSpaces(const std::string &s) {
  size_t a = 0;
  while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r'))
    ++a;
  size_t b = s.size();
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r'))
    --b;
  return s.substr(a, b - a);
}

bool isThematicBreakLine(const std::string &trimmed) {
  if (trimmed.size() < 3)
    return false;
  char marker = trimmed[0];
  if (marker != '-' && marker != '*' && marker != '_')
    return false;
  int count = 0;
  for (char ch : trimmed) {
    if (ch == marker)
      ++count;
    else if (ch != ' ' && ch != '\t')
      return false;
  }
  return count >= 3;
}

bool parseOrderedListLine(const std::string &trimmed, std::string &outPrefix,
                          std::string &outBody) {
  size_t i = 0;
  while (i < trimmed.size() && i < 4 &&
         std::isdigit(static_cast<unsigned char>(trimmed[i]))) {
    ++i;
  }
  if (i == 0 || i + 1 >= trimmed.size())
    return false;
  if ((trimmed[i] == '.' || trimmed[i] == ')') &&
      (trimmed[i + 1] == ' ' || trimmed[i + 1] == '\t')) {
    outPrefix = trimmed.substr(0, i + 1);
    size_t bodyStart = i + 1;
    while (bodyStart < trimmed.size() &&
           (trimmed[bodyStart] == ' ' || trimmed[bodyStart] == '\t'))
      ++bodyStart;
    outBody = trimmed.substr(bodyStart);
    return true;
  }
  return false;
}

bool parseUnorderedListLine(const std::string &trimmed, int level,
                            std::string &outPrefix, std::string &outBody) {
  if (trimmed.size() < 2)
    return false;
  if ((trimmed[0] == '-' || trimmed[0] == '*' || trimmed[0] == '+') &&
      (trimmed[1] == ' ' || trimmed[1] == '\t')) {
    outPrefix = (level > 0) ? "◦" : "•";
    size_t bodyStart = 1;
    while (bodyStart < trimmed.size() &&
           (trimmed[bodyStart] == ' ' || trimmed[bodyStart] == '\t'))
      ++bodyStart;
    outBody = trimmed.substr(bodyStart);
    return true;
  }
  return false;
}

bool isTableSeparatorLine(const std::string &trimmed) {
  if (trimmed.find('-') == std::string::npos ||
      trimmed.find('|') == std::string::npos)
    return false;
  int dashes = 0;
  for (char ch : trimmed) {
    if (ch == '-')
      ++dashes;
    else if (ch != '|' && ch != ':' && ch != ' ' && ch != '\t')
      return false;
  }
  return dashes >= 2;
}

std::vector<std::string> splitTableRow(const std::string &line) {
  std::string t = trimSpaces(line);
  if (!t.empty() && t.front() == '|')
    t.erase(t.begin());
  if (!t.empty() && t.back() == '|')
    t.pop_back();
  std::vector<std::string> cells;
  std::string cur;
  for (size_t i = 0; i < t.size(); ++i) {
    if (t[i] == '\\' && i + 1 < t.size() && t[i + 1] == '|') {
      cur.push_back('|');
      ++i;
      continue;
    }
    if (t[i] == '|') {
      cells.push_back(trimSpaces(cur));
      cur.clear();
    } else {
      cur.push_back(t[i]);
    }
  }
  cells.push_back(trimSpaces(cur));
  return cells;
}

double spaceBeforeBlock(MarkdownBlock::Kind prev, MarkdownBlock::Kind cur,
                        bool isFirst) {
  if (isFirst)
    return 0.0;
  if (cur == MarkdownBlock::Kind::Heading)
    return (prev == MarkdownBlock::Kind::Heading) ? 6.0 : 12.0;
  if (cur == MarkdownBlock::Kind::CodeBlock ||
      cur == MarkdownBlock::Kind::MathBlock ||
      cur == MarkdownBlock::Kind::Table ||
      cur == MarkdownBlock::Kind::BlockQuote)
    return 8.0;
  if (cur == MarkdownBlock::Kind::ThematicBreak)
    return 8.0;
  if (cur == MarkdownBlock::Kind::ListItem)
    return (prev == MarkdownBlock::Kind::ListItem) ? 4.0 : 6.0;
  if (prev == MarkdownBlock::Kind::Heading)
    return 5.0;
  if (prev == MarkdownBlock::Kind::CodeBlock ||
      prev == MarkdownBlock::Kind::MathBlock ||
      prev == MarkdownBlock::Kind::Table ||
      prev == MarkdownBlock::Kind::BlockQuote ||
      prev == MarkdownBlock::Kind::ThematicBreak)
    return 8.0;
  return 8.0;
}

bool isStandaloneMathEnvName(const std::string &env) {
  return env == "equation" || env == "equation*" || env == "align" ||
         env == "align*" || env == "aligned" || env == "gather" ||
         env == "gather*" || env == "multline" || env == "multline*" ||
         env == "split" || env == "cases" || env == "pmatrix" ||
         env == "bmatrix" || env == "Bmatrix" || env == "vmatrix" ||
         env == "Vmatrix" || env == "matrix";
}

bool matchDisplayMathStart(const std::string &trimmed, int &outKind,
                           std::string &outEnvName) {
  if (trimmed.rfind("$$", 0) == 0) {
    if (trimmed.size() == 2) {
      outKind = 1;
      return true;
    }
    size_t closePos = trimmed.find("$$", 2);
    if (closePos == std::string::npos || closePos == trimmed.size() - 2) {
      outKind = 1;
      return true;
    }
    return false;
  }
  if (trimmed.rfind("\\[", 0) == 0) {
    if (trimmed.size() == 2) {
      outKind = 2;
      return true;
    }
    size_t closePos = trimmed.find("\\]", 2);
    if (closePos == std::string::npos || closePos == trimmed.size() - 2) {
      outKind = 2;
      return true;
    }
    return false;
  }
  if (trimmed.rfind("\\begin{", 0) == 0) {
    size_t rb = trimmed.find('}', 7);
    if (rb != std::string::npos) {
      std::string env = trimSpaces(trimmed.substr(7, rb - 7));
      if (isStandaloneMathEnvName(env)) {
        outKind = 3;
        outEnvName = env;
        return true;
      }
    }
  }
  return false;
}

} // namespace

std::string markdownToPangoMarkup(const std::string &md, const Theme &theme) {
  std::string clean = sanitizeUtf8(md);
  std::string codeBgHex = detail::colorToHex(theme.colors.colCodeBg);
  std::string primaryHex = detail::colorToHex(theme.colors.colPrimary);

  std::istringstream iss(clean);
  std::string line;
  std::string out;
  bool inCodeBlock = false;
  bool first = true;

  while (std::getline(iss, line)) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    if (!first)
      out += "\n";
    first = false;

    std::string trimmed = trimSpaces(line);
    if (trimmed.rfind("```", 0) == 0) {
      inCodeBlock = !inCodeBlock;
      if (inCodeBlock) {
        std::string lang = trimSpaces(trimmed.substr(3));
        if (!lang.empty()) {
          out += "<span size=\"smaller\" foreground=\"" + primaryHex + "\">" +
                 escapePangoMarkup(lang) + "</span>";
        }
      }
      continue;
    }

    if (inCodeBlock) {
      out += "<span font_family=\"monospace\" size=\"smaller\" background=\"" +
             codeBgHex + "\"> " + escapePangoMarkup(line) + " </span>";
      continue;
    }

    if (trimmed.rfind("#### ", 0) == 0 || trimmed.rfind("### ", 0) == 0) {
      size_t off = (trimmed[3] == '#') ? 5 : 4;
      out += "<b>" +
             formatInlineMarkdownRich(trimmed.substr(off), codeBgHex,
                                      primaryHex) +
             "</b>";
    } else if (trimmed.rfind("## ", 0) == 0) {
      out += "<span size=\"large\"><b>" +
             formatInlineMarkdownRich(trimmed.substr(3), codeBgHex,
                                      primaryHex) +
             "</b></span>";
    } else if (trimmed.rfind("# ", 0) == 0) {
      out += "<span size=\"x-large\"><b>" +
             formatInlineMarkdownRich(trimmed.substr(2), codeBgHex,
                                      primaryHex) +
             "</b></span>";
    } else {
      std::string pfx, body;
      if (parseUnorderedListLine(trimmed, 0, pfx, body) ||
          parseOrderedListLine(trimmed, pfx, body)) {
        out += escapePangoMarkup(pfx) + " " +
               formatInlineMarkdownRich(body, codeBgHex, primaryHex);
      } else {
        out += formatInlineMarkdownRich(line, codeBgHex, primaryHex);
      }
    }
  }
  return out;
}

MarkdownBlock::MarkdownBlock(MarkdownBlock &&other) noexcept
    : kind(other.kind), level(other.level), prefix(std::move(other.prefix)),
      lang(std::move(other.lang)), sourceKey(std::move(other.sourceKey)),
      markup(std::move(other.markup)), y(other.y), height(other.height),
      padX(other.padX), padTop(other.padTop), padBot(other.padBot),
      layout(other.layout), mathLayout(std::move(other.mathLayout)),
      inlineMaths(std::move(other.inlineMaths)), rows(std::move(other.rows)),
      colWidths(std::move(other.colWidths)),
      rowHeights(std::move(other.rowHeights)),
      cellLayouts(std::move(other.cellLayouts)) {
  other.layout = nullptr;
  other.cellLayouts.clear();
}

MarkdownBlock &MarkdownBlock::operator=(MarkdownBlock &&other) noexcept {
  if (this != &other) {
    destroyLayouts();
    kind = other.kind;
    level = other.level;
    prefix = std::move(other.prefix);
    lang = std::move(other.lang);
    sourceKey = std::move(other.sourceKey);
    markup = std::move(other.markup);
    y = other.y;
    height = other.height;
    padX = other.padX;
    padTop = other.padTop;
    padBot = other.padBot;
    layout = other.layout;
    mathLayout = std::move(other.mathLayout);
    inlineMaths = std::move(other.inlineMaths);
    rows = std::move(other.rows);
    colWidths = std::move(other.colWidths);
    rowHeights = std::move(other.rowHeights);
    cellLayouts = std::move(other.cellLayouts);
    other.layout = nullptr;
    other.cellLayouts.clear();
  }
  return *this;
}

MarkdownBlock::~MarkdownBlock() { destroyLayouts(); }

void MarkdownBlock::destroyLayouts() {
  if (layout) {
    g_object_unref(layout);
    layout = nullptr;
  }
  mathLayout.reset();
  inlineMaths.clear();
  for (PangoLayout *cl : cellLayouts) {
    if (cl)
      g_object_unref(cl);
  }
  cellLayouts.clear();
}

void MarkdownDoc::clear() {
  blocks_.clear();
  lastMd_.clear();
  lastThemeKey_.clear();
  lastWidth_ = 0.0;
  lastFontSize_ = 0.0;
  totalHeight_ = 0.0;
}

void MarkdownDoc::update(const std::string &md, double width,
                         const Theme &theme, double baseFontSize) {
  width = std::max(60.0, width);
  std::string codeBgHex = detail::colorToHex(theme.colors.colCodeBg);
  std::string primaryHex = detail::colorToHex(theme.colors.colPrimary);
  std::string themeKey =
      codeBgHex + "|" + primaryHex + "|" + theme.fontMain + "|" + theme.fontMono;

  if (md == lastMd_ && std::abs(width - lastWidth_) < 0.5 &&
      std::abs(baseFontSize - lastFontSize_) < 0.05 &&
      themeKey == lastThemeKey_) {
    return;
  }

  bool canReuseLayouts = std::abs(width - lastWidth_) < 0.5 &&
                         std::abs(baseFontSize - lastFontSize_) < 0.05 &&
                         themeKey == lastThemeKey_;

  lastMd_ = md;
  lastThemeKey_ = themeKey;
  lastWidth_ = width;
  lastFontSize_ = baseFontSize;

  std::string clean = sanitizeUtf8(md);
  std::vector<std::string> lines;
  {
    std::istringstream iss(clean);
    std::string ln;
    while (std::getline(iss, ln)) {
      if (!ln.empty() && ln.back() == '\r')
        ln.pop_back();
      lines.push_back(std::move(ln));
    }
  }

  std::vector<MarkdownBlock> newBlocks;
  size_t i = 0;
  while (i < lines.size()) {
    const std::string &rawLine = lines[i];
    std::string trimmed = trimSpaces(rawLine);
    if (trimmed.empty()) {
      ++i;
      continue;
    }

    if (trimmed.rfind("```", 0) == 0) {
      MarkdownBlock b;
      b.kind = MarkdownBlock::Kind::CodeBlock;
      b.lang = trimSpaces(trimmed.substr(3));
      std::string codeBody;
      ++i;
      while (i < lines.size()) {
        std::string ct = trimSpaces(lines[i]);
        if (ct.rfind("```", 0) == 0 && ct.size() <= 4) {
          ++i;
          break;
        }
        if (!codeBody.empty())
          codeBody += "\n";
        codeBody += lines[i];
        ++i;
      }
      b.sourceKey = "C|" + b.lang + "|" + codeBody;
      b.markup = codeBody;
      newBlocks.push_back(std::move(b));
      continue;
    }

    {
      int dKind = 0;
      std::string envName;
      if (matchDisplayMathStart(trimmed, dKind, envName)) {
        std::string mathSrc;
        if (dKind == 1) {
          if (trimmed.size() > 2) {
            size_t closePos = trimmed.find("$$", 2);
            if (closePos != std::string::npos) {
              mathSrc = trimSpaces(trimmed.substr(2, closePos - 2));
              ++i;
            } else {
              mathSrc = trimSpaces(trimmed.substr(2));
              ++i;
              while (i < lines.size()) {
                std::string lt = trimSpaces(lines[i]);
                if (lt == "$$") {
                  ++i;
                  break;
                }
                if (lt.size() >= 2 && lt.compare(lt.size() - 2, 2, "$$") == 0) {
                  if (!mathSrc.empty())
                    mathSrc += "\n";
                  mathSrc += trimSpaces(lt.substr(0, lt.size() - 2));
                  ++i;
                  break;
                }
                if (!mathSrc.empty())
                  mathSrc += "\n";
                mathSrc += lines[i];
                ++i;
              }
            }
          } else {
            ++i;
            while (i < lines.size()) {
              std::string lt = trimSpaces(lines[i]);
              if (lt == "$$") {
                ++i;
                break;
              }
              if (lt.size() >= 2 && lt.compare(lt.size() - 2, 2, "$$") == 0) {
                if (!mathSrc.empty())
                  mathSrc += "\n";
                mathSrc += trimSpaces(lt.substr(0, lt.size() - 2));
                ++i;
                break;
              }
              if (!mathSrc.empty())
                mathSrc += "\n";
              mathSrc += lines[i];
              ++i;
            }
          }
        } else if (dKind == 2) {
          if (trimmed.size() > 2) {
            size_t closePos = trimmed.find("\\]", 2);
            if (closePos != std::string::npos) {
              mathSrc = trimSpaces(trimmed.substr(2, closePos - 2));
              ++i;
            } else {
              mathSrc = trimSpaces(trimmed.substr(2));
              ++i;
              while (i < lines.size()) {
                std::string lt = trimSpaces(lines[i]);
                if (lt == "\\]") {
                  ++i;
                  break;
                }
                if (lt.size() >= 2 && lt.compare(lt.size() - 2, 2, "\\]") == 0) {
                  if (!mathSrc.empty())
                    mathSrc += "\n";
                  mathSrc += trimSpaces(lt.substr(0, lt.size() - 2));
                  ++i;
                  break;
                }
                if (!mathSrc.empty())
                  mathSrc += "\n";
                mathSrc += lines[i];
                ++i;
              }
            }
          } else {
            ++i;
            while (i < lines.size()) {
              std::string lt = trimSpaces(lines[i]);
              if (lt == "\\]") {
                ++i;
                break;
              }
              if (lt.size() >= 2 && lt.compare(lt.size() - 2, 2, "\\]") == 0) {
                if (!mathSrc.empty())
                  mathSrc += "\n";
                mathSrc += trimSpaces(lt.substr(0, lt.size() - 2));
                ++i;
                break;
              }
              if (!mathSrc.empty())
                mathSrc += "\n";
              mathSrc += lines[i];
              ++i;
            }
          }
        } else {
          std::string endTag = "\\end{" + envName + "}";
          mathSrc = rawLine;
          ++i;
          if (trimmed.find(endTag) == std::string::npos) {
            while (i < lines.size()) {
              mathSrc += "\n" + lines[i];
              if (lines[i].find(endTag) != std::string::npos) {
                ++i;
                break;
              }
              ++i;
            }
          }
        }
        MarkdownBlock b;
        b.kind = MarkdownBlock::Kind::MathBlock;
        b.sourceKey = "M|" + mathSrc;
        b.markup = mathSrc;
        newBlocks.push_back(std::move(b));
        continue;
      }
    }

    if (trimmed[0] == '#') {
      int hLevel = 0;
      while (hLevel < 4 && static_cast<size_t>(hLevel) < trimmed.size() &&
             trimmed[hLevel] == '#')
        ++hLevel;
      if (hLevel > 0 && static_cast<size_t>(hLevel) < trimmed.size() &&
          trimmed[hLevel] == ' ') {
        std::string hText = trimSpaces(trimmed.substr(hLevel + 1));
        MarkdownBlock b;
        b.kind = MarkdownBlock::Kind::Heading;
        b.level = hLevel;
        b.sourceKey = "H" + std::to_string(hLevel) + "|" + hText;
        b.markup = formatInlineMarkdownRich(hText, codeBgHex, primaryHex, 0,
                                            &b.inlineMaths);
        newBlocks.push_back(std::move(b));
        ++i;
        continue;
      }
    }

    if (isThematicBreakLine(trimmed)) {
      MarkdownBlock b;
      b.kind = MarkdownBlock::Kind::ThematicBreak;
      b.sourceKey = "HR";
      newBlocks.push_back(std::move(b));
      ++i;
      continue;
    }

    if (trimmed.find('|') != std::string::npos && i + 1 < lines.size() &&
        isTableSeparatorLine(trimSpaces(lines[i + 1]))) {
      MarkdownBlock b;
      b.kind = MarkdownBlock::Kind::Table;
      std::string rawTable = lines[i] + "\n" + lines[i + 1];
      auto hdr = splitTableRow(lines[i]);
      b.rows.push_back(std::move(hdr));
      i += 2;
      while (i < lines.size()) {
        std::string rt = trimSpaces(lines[i]);
        if (rt.empty() || rt.find('|') == std::string::npos)
          break;
        rawTable += "\n" + lines[i];
        b.rows.push_back(splitTableRow(lines[i]));
        ++i;
      }
      b.sourceKey = "T|" + rawTable;
      newBlocks.push_back(std::move(b));
      continue;
    }

    if (trimmed[0] == '>') {
      std::string qText;
      while (i < lines.size()) {
        std::string qt = trimSpaces(lines[i]);
        if (qt.empty() || qt[0] != '>')
          break;
        std::string piece = trimSpaces(qt.substr(1));
        if (!qText.empty())
          qText += "\n";
        qText += piece;
        ++i;
      }
      MarkdownBlock b;
      b.kind = MarkdownBlock::Kind::BlockQuote;
      b.sourceKey = "Q|" + qText;
      b.markup = formatInlineMarkdownRich(qText, codeBgHex, primaryHex, 0,
                                          &b.inlineMaths);
      newBlocks.push_back(std::move(b));
      continue;
    }

    {
      size_t leadingSpaces = 0;
      while (leadingSpaces < rawLine.size() && rawLine[leadingSpaces] == ' ')
        ++leadingSpaces;
      int indentLvl = std::clamp(static_cast<int>(leadingSpaces / 2), 0, 3);
      std::string pfx, body;
      if (parseUnorderedListLine(trimmed, indentLvl, pfx, body) ||
          parseOrderedListLine(trimmed, pfx, body)) {
        MarkdownBlock b;
        b.kind = MarkdownBlock::Kind::ListItem;
        b.level = indentLvl;
        b.prefix = pfx;
        b.sourceKey = "L" + std::to_string(indentLvl) + "|" + pfx + "|" + body;
        b.markup = formatInlineMarkdownRich(body, codeBgHex, primaryHex, 0,
                                            &b.inlineMaths);
        newBlocks.push_back(std::move(b));
        ++i;
        continue;
      }
    }

    {
      std::string pText = trimmed;
      ++i;
      while (i < lines.size()) {
        const std::string &nr = lines[i];
        std::string nt = trimSpaces(nr);
        if (nt.empty() || nt.rfind("```", 0) == 0 || nt[0] == '>' ||
            isThematicBreakLine(nt))
          break;
        if (nt[0] == '#') {
          int hl = 0;
          while (hl < 4 && static_cast<size_t>(hl) < nt.size() && nt[hl] == '#')
            ++hl;
          if (hl > 0 && static_cast<size_t>(hl) < nt.size() && nt[hl] == ' ')
            break;
        }
        std::string tpfx, tbody;
        if (parseUnorderedListLine(nt, 0, tpfx, tbody) ||
            parseOrderedListLine(nt, tpfx, tbody))
          break;
        if (nt.find('|') != std::string::npos && i + 1 < lines.size() &&
            isTableSeparatorLine(trimSpaces(lines[i + 1])))
          break;
        {
          int dKind = 0;
          std::string envName;
          if (matchDisplayMathStart(nt, dKind, envName))
            break;
        }
        pText += "\n" + nt;
        ++i;
      }
      MarkdownBlock b;
      b.kind = MarkdownBlock::Kind::Paragraph;
      b.sourceKey = "P|" + pText;
      b.markup = formatInlineMarkdownRich(pText, codeBgHex, primaryHex, 0,
                                          &b.inlineMaths);
      newBlocks.push_back(std::move(b));
    }
  }

  PangoContext *ctx = detail::sharedTextContext();
  double curY = 0.0;
  for (size_t idx = 0; idx < newBlocks.size(); ++idx) {
    MarkdownBlock &b = newBlocks[idx];
    if (idx > 0) {
      curY += spaceBeforeBlock(newBlocks[idx - 1].kind, b.kind, false);
    }
    b.y = curY;

    bool reused = false;
    if (canReuseLayouts && idx < blocks_.size()) {
      MarkdownBlock &prev = blocks_[idx];
      if (prev.kind == b.kind && prev.level == b.level &&
          prev.prefix == b.prefix && prev.lang == b.lang &&
          prev.sourceKey == b.sourceKey &&
          (prev.layout != nullptr || prev.mathLayout != nullptr ||
           !prev.cellLayouts.empty() ||
           prev.kind == MarkdownBlock::Kind::ThematicBreak)) {
        b.layout = prev.layout;
        prev.layout = nullptr;
        b.mathLayout = std::move(prev.mathLayout);
        b.inlineMaths = std::move(prev.inlineMaths);
        b.cellLayouts = std::move(prev.cellLayouts);
        prev.cellLayouts.clear();
        b.colWidths = std::move(prev.colWidths);
        b.rowHeights = std::move(prev.rowHeights);
        b.height = prev.height;
        b.padX = prev.padX;
        b.padTop = prev.padTop;
        b.padBot = prev.padBot;
        reused = true;
      }
    }

    if (!reused) {
      if (b.kind == MarkdownBlock::Kind::ThematicBreak) {
        b.height = 10.0;
      } else if (b.kind == MarkdownBlock::Kind::MathBlock) {
        b.padX = 14.0;
        b.padTop = 12.0;
        b.padBot = 12.0;
        b.mathLayout = layoutLatexMath(b.markup, baseFontSize * 1.12, true,
                                       std::max(60.0, width - b.padX * 2));
        b.height = b.padTop + std::max(22.0, b.mathLayout->totalHeight()) +
                   b.padBot;
      } else if (b.kind == MarkdownBlock::Kind::CodeBlock) {
        b.padX = 12.0;
        b.padTop = b.lang.empty() ? 10.0 : 28.0;
        b.padBot = 10.0;
        b.layout = pango_layout_new(ctx);
        pango_layout_set_font_description(
            b.layout,
            detail::getCachedTextFontDesc(
                theme.fontMono, std::max(11.5, baseFontSize - 1.5), 400));
        pango_layout_set_width(
            b.layout,
            static_cast<int>(std::max(40.0, width - b.padX * 2) * PANGO_SCALE));
        pango_layout_set_wrap(b.layout, PANGO_WRAP_WORD_CHAR);
        pango_layout_set_height(b.layout, -1);
        pango_layout_set_spacing(b.layout, static_cast<int>(2.0 * PANGO_SCALE));
        pango_layout_set_text(b.layout, b.markup.c_str(),
                              static_cast<int>(b.markup.size()));
        int lw = 0, lh = 0;
        pango_layout_get_pixel_size(b.layout, &lw, &lh);
        b.height = b.padTop + std::max(14, lh) + b.padBot;
      } else if (b.kind == MarkdownBlock::Kind::Table && !b.rows.empty()) {
        size_t numCols = 0;
        for (const auto &row : b.rows)
          numCols = std::max(numCols, row.size());
        if (numCols == 0) {
          b.height = 0.0;
        } else {
          std::vector<double> desired(numCols, 56.0);
          PangoLayout *probe = detail::sharedTextLayout();
          for (size_t r = 0; r < b.rows.size(); ++r) {
            for (size_t c = 0; c < numCols; ++c) {
              std::string cellRaw =
                  (c < b.rows[r].size()) ? b.rows[r][c] : "";
              detail::resetSharedLayout(probe);
              pango_layout_set_font_description(
                  probe,
                  detail::getCachedTextFontDesc(
                      theme.fontMain, baseFontSize - 1.0, r == 0 ? 600 : 400));
              std::vector<std::string> cellMaths;
              std::string cellMk = formatInlineMarkdownRich(
                  cellRaw, codeBgHex, primaryHex, 0, &cellMaths);
              detail::applyMarkupWithInlineMath(
                  probe, cellMk, cellMaths, baseFontSize - 1.0, width * 0.5);
              int cw = 0, ch = 0;
              pango_layout_get_pixel_size(probe, &cw, &ch);
              desired[c] = std::max(desired[c], static_cast<double>(cw) + 18.0);
            }
          }
          double sumW = 0.0;
          for (double w0 : desired)
            sumW += w0;
          b.colWidths.resize(numCols);
          if (sumW > 0.0) {
            double scale = (sumW > width) ? (width / sumW) : 1.0;
            if (sumW < width && sumW > width * 0.72)
              scale = width / sumW;
            for (size_t c = 0; c < numCols; ++c)
              b.colWidths[c] = std::max(40.0, desired[c] * scale);
          }

          b.rowHeights.resize(b.rows.size(), 28.0);
          b.cellLayouts.resize(b.rows.size() * numCols, nullptr);
          double totalTableH = 0.0;
          for (size_t r = 0; r < b.rows.size(); ++r) {
            double maxRowH = 22.0;
            for (size_t c = 0; c < numCols; ++c) {
              std::string cellRaw =
                  (c < b.rows[r].size()) ? b.rows[r][c] : "";
              PangoLayout *cl = pango_layout_new(ctx);
              pango_layout_set_font_description(
                  cl, detail::getCachedTextFontDesc(
                          theme.fontMain, baseFontSize - 1.0,
                          r == 0 ? 600 : 400));
              pango_layout_set_width(
                  cl, static_cast<int>(std::max(24.0, b.colWidths[c] - 16.0) *
                                       PANGO_SCALE));
              pango_layout_set_wrap(cl, PANGO_WRAP_WORD_CHAR);
              pango_layout_set_height(cl, -1);
              pango_layout_set_spacing(cl, static_cast<int>(2.0 * PANGO_SCALE));
              std::vector<std::string> cellMaths;
              std::string cellMk = formatInlineMarkdownRich(
                  cellRaw, codeBgHex, primaryHex, 0, &cellMaths);
              detail::applyMarkupWithInlineMath(
                  cl, cellMk, cellMaths, baseFontSize - 1.0,
                  std::max(24.0, b.colWidths[c] - 16.0));
              int lw = 0, lh = 0;
              pango_layout_get_pixel_size(cl, &lw, &lh);
              b.cellLayouts[r * numCols + c] = cl;
              maxRowH = std::max(maxRowH, static_cast<double>(lh) + 12.0);
            }
            b.rowHeights[r] = maxRowH;
            totalTableH += maxRowH;
          }
          b.height = totalTableH;
        }
      } else {
        double fontSize = baseFontSize;
        int weight = 400;
        double availW = width;
        if (b.kind == MarkdownBlock::Kind::Heading) {
          weight = 600;
          if (b.level == 1)
            fontSize = baseFontSize + 4.0;
          else if (b.level == 2)
            fontSize = baseFontSize + 2.0;
          else if (b.level == 3)
            fontSize = baseFontSize + 0.5;
        } else if (b.kind == MarkdownBlock::Kind::ListItem) {
          b.padX = 20.0 + b.level * 14.0;
          availW = std::max(40.0, width - b.padX);
        } else if (b.kind == MarkdownBlock::Kind::BlockQuote) {
          b.padX = 14.0;
          b.padTop = 6.0;
          b.padBot = 6.0;
          availW = std::max(40.0, width - b.padX - 8.0);
        }

        b.layout = pango_layout_new(ctx);
        pango_layout_set_font_description(
            b.layout,
            detail::getCachedTextFontDesc(theme.fontMain, fontSize, weight));
        pango_layout_set_width(
            b.layout, static_cast<int>(std::max(40.0, availW) * PANGO_SCALE));
        pango_layout_set_wrap(b.layout, PANGO_WRAP_WORD_CHAR);
        pango_layout_set_height(b.layout, -1);
        pango_layout_set_spacing(b.layout, static_cast<int>(3.0 * PANGO_SCALE));
        detail::applyMarkupWithInlineMath(b.layout, b.markup, b.inlineMaths,
                                          fontSize, availW);
        int lw = 0, lh = 0;
        pango_layout_get_pixel_size(b.layout, &lw, &lh);
        b.height = b.padTop + static_cast<double>(lh) + b.padBot;
      }
    }

    curY += b.height;
  }

  blocks_ = std::move(newBlocks);
  totalHeight_ = curY;
}

void MarkdownDoc::draw(cairo_t *cr, double x, double y, double visibleTop,
                       double visibleBottom, const Theme &theme,
                       double alpha) const {
  if (blocks_.empty() || alpha <= 0.005)
    return;
  const auto &c = theme.colors;
  const auto &m3 = theme.m3;

  for (const auto &b : blocks_) {
    double by = y + b.y;
    if (by + b.height < visibleTop - 16.0)
      continue;
    if (by > visibleBottom + 16.0)
      break;

    switch (b.kind) {
    case MarkdownBlock::Kind::ThematicBreak: {
      drawRoundedRect(cr, x, by + 4.5, lastWidth_, 1.0, 0.0,
                      c.colOutlineVariant.withAlpha(0.55 * alpha));
      break;
    }

    case MarkdownBlock::Kind::CodeBlock: {
      Color boxBg = (m3.darkmode ? m3.m3surfaceContainerLowest
                                 : m3.m3surfaceContainerLow)
                        .withAlpha(alpha);
      Color border = c.colOutlineVariant.withAlpha(0.45 * alpha);
      drawRoundedRect(cr, x, by, lastWidth_, b.height, 12.0, boxBg, border,
                      1.0);
      if (!b.lang.empty()) {
        Color hdrBg = m3.m3surfaceContainer.withAlpha(0.75 * alpha);
        drawRoundedRect(cr, x + 1.0, by + 1.0, lastWidth_ - 2.0, 22.0, 10.0,
                        hdrBg);
        drawText(cr, b.lang, theme.fontMain, 11.0,
                 m3.m3onSurfaceVariant.withAlpha(alpha), x + b.padX, by + 2.0,
                 lastWidth_ - b.padX * 2, 18.0, TextAlign::Left, false, 500);
      }
      if (b.layout) {
        cairo_save(cr);
        setColor(cr, c.colOnLayer0, alpha);
        cairo_move_to(cr, x + b.padX, by + b.padTop);
        pango_cairo_show_layout(cr, b.layout);
        cairo_restore(cr);
      }
      break;
    }

    case MarkdownBlock::Kind::MathBlock: {
      Color boxBg = (m3.darkmode ? m3.m3surfaceContainerLowest
                                 : m3.m3surfaceContainerLow)
                        .withAlpha(0.70 * alpha);
      Color border = c.colOutlineVariant.withAlpha(0.35 * alpha);
      drawRoundedRect(cr, x, by, lastWidth_, b.height, 12.0, boxBg, border,
                      1.0);
      if (b.mathLayout) {
        double availW = std::max(10.0, lastWidth_ - b.padX * 2.0);
        double drawX =
            x + b.padX + std::max(0.0, (availW - b.mathLayout->width) * 0.5);
        double baselineY = by + b.padTop + b.mathLayout->ascent;
        drawMathLayout(cr, *b.mathLayout, drawX, baselineY,
                       c.colOnLayer0.withAlpha(alpha));
      }
      break;
    }

    case MarkdownBlock::Kind::ListItem: {
      double indent = b.level * 14.0;
      drawText(cr, b.prefix, theme.fontMain, lastFontSize_,
               c.colPrimary.withAlpha(alpha), x + indent, by, b.padX - indent,
               20.0, TextAlign::Left, false, 600);
      if (b.layout) {
        cairo_save(cr);
        setColor(cr, c.colOnLayer0, alpha);
        cairo_move_to(cr, x + b.padX, by);
        pango_cairo_show_layout(cr, b.layout);
        cairo_restore(cr);
      }
      break;
    }

    case MarkdownBlock::Kind::BlockQuote: {
      drawRoundedRect(cr, x, by, lastWidth_, b.height, 8.0,
                      m3.m3surfaceContainerLow.withAlpha(0.55 * alpha));
      drawRoundedRect(cr, x, by + 2.0, 3.0, std::max(4.0, b.height - 4.0), 1.5,
                      c.colPrimary.withAlpha(0.85 * alpha));
      if (b.layout) {
        cairo_save(cr);
        setColor(cr, m3.m3onSurfaceVariant, alpha);
        cairo_move_to(cr, x + b.padX, by + b.padTop);
        pango_cairo_show_layout(cr, b.layout);
        cairo_restore(cr);
      }
      break;
    }

    case MarkdownBlock::Kind::Table: {
      if (b.colWidths.empty() || b.rowHeights.empty())
        break;
      double totalW = 0.0;
      for (double cw : b.colWidths)
        totalW += cw;
      totalW = std::min(totalW, lastWidth_);

      drawRoundedRect(cr, x, by, totalW, b.height, 10.0,
                      m3.m3surfaceContainerLowest.withAlpha(0.6 * alpha),
                      c.colOutlineVariant.withAlpha(0.45 * alpha), 1.0);
      drawRoundedRect(cr, x + 1.0, by + 1.0, std::max(0.0, totalW - 2.0),
                      std::max(0.0, b.rowHeights[0] - 1.0), 9.0,
                      m3.m3surfaceContainerHigh.withAlpha(0.85 * alpha));

      size_t numCols = b.colWidths.size();
      double ry = by;
      for (size_t r = 0; r < b.rows.size(); ++r) {
        double rh = b.rowHeights[r];
        if (r > 0) {
          drawRoundedRect(cr, x + 1.0, ry, std::max(0.0, totalW - 2.0), 1.0,
                          0.0, c.colOutlineVariant.withAlpha(0.32 * alpha));
        }
        double cx = x;
        for (size_t col = 0; col < numCols; ++col) {
          double cw = b.colWidths[col];
          if (col > 0) {
            drawRoundedRect(cr, cx, by + 1.0, 1.0,
                            std::max(0.0, b.height - 2.0), 0.0,
                            c.colOutlineVariant.withAlpha(0.25 * alpha));
          }
          PangoLayout *cl = b.cellLayouts[r * numCols + col];
          if (cl) {
            cairo_save(cr);
            setColor(cr, c.colOnLayer0, alpha);
            cairo_move_to(cr, cx + 8.0, ry + 6.0);
            pango_cairo_show_layout(cr, cl);
            cairo_restore(cr);
          }
          cx += cw;
        }
        ry += rh;
      }
      break;
    }

    case MarkdownBlock::Kind::Heading:
    case MarkdownBlock::Kind::Paragraph: {
      if (b.layout) {
        cairo_save(cr);
        setColor(cr, c.colOnLayer0, alpha);
        cairo_move_to(cr, x, by);
        pango_cairo_show_layout(cr, b.layout);
        cairo_restore(cr);
      }
      break;
    }
    }
  }
}

} // namespace lui

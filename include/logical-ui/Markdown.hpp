#pragma once

#include <logical-ui/Export.hpp>
#include <logical-ui/LatexMath.hpp>
#include <logical-ui/Types.hpp>

#include <cairo/cairo.h>
#include <memory>
#include <pango/pangocairo.h>
#include <string>
#include <vector>

namespace lui {

LUI_API std::string markdownToPangoMarkup(const std::string &md,
                                          const Theme &theme);

// Cached, incrementally updated block-based Markdown document renderer.
struct LUI_API MarkdownBlock {
  enum class Kind {
    Paragraph,
    Heading,
    CodeBlock,
    MathBlock,
    ListItem,
    BlockQuote,
    ThematicBreak,
    Table
  };

  MarkdownBlock() = default;
  MarkdownBlock(MarkdownBlock &&other) noexcept;
  MarkdownBlock &operator=(MarkdownBlock &&other) noexcept;
  MarkdownBlock(const MarkdownBlock &) = delete;
  MarkdownBlock &operator=(const MarkdownBlock &) = delete;
  ~MarkdownBlock();

  void destroyLayouts();

  Kind kind = Kind::Paragraph;
  int level = 0; // heading level (1-4) or list indent depth (0-3)
  std::string prefix;
  std::string lang;
  std::string sourceKey;
  std::string markup;

  double y = 0.0;
  double height = 0.0;
  double padX = 0.0;
  double padTop = 0.0;
  double padBot = 0.0;

  PangoLayout *layout = nullptr;
  std::shared_ptr<MathLayout> mathLayout;
  std::vector<std::string> inlineMaths;

  // Table data & cached cell layouts
  std::vector<std::vector<std::string>> rows;
  std::vector<double> colWidths;
  std::vector<double> rowHeights;
  std::vector<PangoLayout *> cellLayouts;
};

class LUI_API MarkdownDoc {
public:
  MarkdownDoc() = default;
  MarkdownDoc(MarkdownDoc &&) noexcept = default;
  MarkdownDoc &operator=(MarkdownDoc &&) noexcept = default;
  MarkdownDoc(const MarkdownDoc &) = delete;
  MarkdownDoc &operator=(const MarkdownDoc &) = delete;
  ~MarkdownDoc() { clear(); }

  void update(const std::string &md, double width, const Theme &theme,
              double baseFontSize = 14.5);

  double totalHeight() const { return totalHeight_; }
  bool empty() const { return blocks_.empty(); }
  void clear();

  void draw(cairo_t *cr, double x, double y, double visibleTop,
            double visibleBottom, const Theme &theme,
            double alpha = 1.0) const;

private:
  std::vector<MarkdownBlock> blocks_;
  std::string lastMd_;
  std::string lastThemeKey_;
  double lastWidth_ = 0.0;
  double lastFontSize_ = 0.0;
  double totalHeight_ = 0.0;
};

} // namespace lui

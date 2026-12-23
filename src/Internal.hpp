#pragma once

#include <logical-ui/Types.hpp>

#include <pango/pangocairo.h>
#include <string>
#include <vector>

namespace lui::detail {

PangoContext *sharedTextContext();
PangoLayout *sharedTextLayout();
PangoLayout *sharedIconLayout();
void resetSharedLayout(PangoLayout *layout);

PangoFontDescription *getCachedTextFontDesc(const std::string &family,
                                            double sizePx, int weight);

void applyValidatedMarkup(PangoLayout *layout, const std::string &markup);
void applyMarkupWithInlineMath(PangoLayout *layout, const std::string &markup,
                               const std::vector<std::string> &mathExprs,
                               double fontSize, double maxWidth);

std::string colorToHex(const Color &c);

} // namespace lui::detail

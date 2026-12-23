#pragma once

#include <logical-ui/Export.hpp>
#include <logical-ui/TextLayout.hpp>
#include <logical-ui/Types.hpp>

#include <cairo/cairo.h>
#include <cstddef>
#include <string>
#include <vector>

namespace lui {

struct CardProps {
  Rect rect{};
  double cornerRadius = 24.0;
  Color background{};
  Color borderColor{0, 0, 0, 0};
  double borderWidth = 1.0;
  Color shadowColor{0, 0, 0, 0};
  double shadowSpread = 14.0;
  double shadowOffsetY = 4.0;
  bool darkmode = true;
  bool specularRim = true;
  double alpha = 1.0;
};

LUI_API void drawCard(cairo_t *cr, const CardProps &props);

enum class ButtonStyle { Filled, Tonal, Outlined, Text };

struct ButtonProps {
  Rect rect{};
  std::string label;
  std::string icon;
  ButtonStyle style = ButtonStyle::Filled;
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
  double fontSize = 14.0;
  double iconSize = 18.0;
  int fontWeight = 500;
  double maxSquircleRadius = 12.0;
  bool iconFilled = false;
};

LUI_API double drawButton(cairo_t *cr, const Theme &theme,
                          const ButtonProps &props);

struct IconButtonProps {
  Rect rect{};
  std::string icon;
  Color iconColor{};
  bool useThemeIconColor = false;
  double iconSize = 18.0;
  bool filled = false;
  double activeFrac = 0.0;
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
};

LUI_API double drawIconButton(cairo_t *cr, const Theme &theme,
                              const IconButtonProps &props);

struct MorphFabProps {
  Rect rect{};
  std::string idleIcon = "arrow_upward";
  std::string activeIcon = "stop";
  double readyFrac = 0.0;
  double activeFrac = 0.0;
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
  double iconSize = 18.0;
  double morphCornerRadius = 11.0;
};

LUI_API double drawMorphFab(cairo_t *cr, const Theme &theme,
                            const MorphFabProps &props);

struct DropdownTriggerProps {
  Rect rect{};
  std::string label;
  std::string leadingIcon = "auto_awesome";
  double openFrac = 0.0;
  double chevronProgress = 0.0;
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
};

LUI_API double drawDropdownTrigger(cairo_t *cr, const Theme &theme,
                                   const DropdownTriggerProps &props);

struct MenuItem {
  std::string label;
  std::string subtitle;
  bool selected = false;
  double hover = 0.0;
  double press = 0.0;
};

struct MenuProps {
  Rect rect{};
  std::vector<Rect> itemRects;
  std::vector<MenuItem> items;
  std::string emptyText;
  double openAlpha = 1.0;
  bool darkmode = true;
  bool openUpward = true;
};

LUI_API Rect computeMenuLayout(const Rect &anchor, size_t itemCount,
                               double width, double itemHeight, bool openUpward,
                               std::vector<Rect> &outItemRects,
                               double padding = 6.0, double gapY = 8.0);

LUI_API void drawMenu(cairo_t *cr, const Theme &theme, const MenuProps &props);

struct SegmentedOption {
  std::string key;
  std::string label;
  double hover = 0.0;
  double press = 0.0;
};

struct SegmentedBarProps {
  Rect rect{};
  std::vector<SegmentedOption> options;
  size_t selectedIndex = 0;
  double indicatorPos = 0.0;
  double alpha = 1.0;
};

LUI_API std::vector<Rect> computeSegmentedBarRects(const Rect &barRect,
                                                   size_t count);

LUI_API void drawSegmentedBar(cairo_t *cr, const Theme &theme,
                              const SegmentedBarProps &props);

struct TogglePillOption {
  std::string icon;
  std::string label;
  double hover = 0.0;
  double press = 0.0;
};

struct TogglePillProps {
  Rect rect{};
  std::vector<Rect> segmentRects;
  std::vector<TogglePillOption> options;
  size_t activeIndex = 0;
  double slideFrac = 0.0;
  bool iconsOnly = false;
  double alpha = 1.0;
};

LUI_API std::vector<Rect> computeTogglePillRects(const Rect &pillRect,
                                                 size_t count,
                                                 double inset = 2.0);

LUI_API void drawTogglePill(cairo_t *cr, const Theme &theme,
                            const TogglePillProps &props);

struct SwitchProps {
  Rect rect{};
  double posT = 0.0;
  double colorT = 0.0;
  double press = 0.0;
  double alpha = 1.0;
};

struct SwitchRowProps {
  Rect rect{};
  std::string title;
  std::string subtitle;
  double posT = 0.0;
  double colorT = 0.0;
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
};

LUI_API void drawSwitch(cairo_t *cr, const Theme &theme,
                        const SwitchProps &props);

LUI_API double drawSwitchRow(cairo_t *cr, const Theme &theme,
                             const SwitchRowProps &props);

struct StepperRowLayout {
  Rect rowRect{};
  Rect minusRect{};
  Rect valueRect{};
  Rect plusRect{};
};

struct StepperRowProps {
  StepperRowLayout layout{};
  std::string title;
  std::string valueText;
  double minusHover = 0.0;
  double minusPress = 0.0;
  double plusHover = 0.0;
  double plusPress = 0.0;
  double alpha = 1.0;
};

LUI_API StepperRowLayout computeStepperRowLayout(double x, double y, double w,
                                                 double h = 54.0);

LUI_API void drawStepperRow(cairo_t *cr, const Theme &theme,
                            const StepperRowProps &props);

struct TextFieldProps {
  Rect rect{};
  std::string label;
  std::string displayText;
  std::string placeholder;
  bool focused = false;
  InputTextLayout *layout = nullptr;
  double scrollX = 0.0;
  size_t caretDisplayPos = 0;
  bool hasSelection = false;
  size_t selStartDisplay = 0;
  size_t selEndDisplay = 0;
  double caretAlpha = 0.0;
  double alpha = 1.0;
};

LUI_API void drawTextField(cairo_t *cr, const Theme &theme,
                           const TextFieldProps &props);

struct NavRailItem {
  std::string icon;
  std::string label;
  bool active = false;
  double hover = 0.0;
  double press = 0.0;
};

struct NavRailItemRects {
  Rect hitRect{};
  Rect pillRect{};
  double labelY = 0.0;
};

struct NavRailProps {
  double width = 88.0;
  double height = 600.0;
  double startY = 78.0;
  double itemPitch = 74.0;
  double activePillY = 78.0;
  std::vector<NavRailItem> items;
  double alpha = 1.0;
};

LUI_API std::vector<NavRailItemRects>
computeNavRailRects(double width, double startY, size_t itemCount,
                    double itemPitch = 74.0);

LUI_API void drawNavRail(cairo_t *cr, const Theme &theme,
                         const NavRailProps &props);

struct SnackbarProps {
  Rect rect{};
  std::string text;
  bool isError = false;
  double showAnim = 0.0;
};

LUI_API void drawSnackbar(cairo_t *cr, const Theme &theme,
                          const SnackbarProps &props);

struct ListRowProps {
  Rect rect{};
  std::string title;
  std::string trailingText;
  double trailingWidth = 0.0;
  std::string icon = "chat_bubble_outline";
  std::string activeIcon = "chat_bubble";
  bool active = false;
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
};

LUI_API double drawListRow(cairo_t *cr, const Theme &theme,
                           const ListRowProps &props);

struct ActionCardProps {
  Rect rect{};
  std::string label;
  double textHeight = 0.0;
  bool singleCol = true;
  std::string icon = "subdirectory_arrow_right";
  double hover = 0.0;
  double press = 0.0;
  double alpha = 1.0;
};

LUI_API double drawActionCard(cairo_t *cr, const Theme &theme,
                              const ActionCardProps &props);

} // namespace lui

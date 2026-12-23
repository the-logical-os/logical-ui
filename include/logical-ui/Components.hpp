#pragma once

// Material 3 (Expressive) component set, second generation.
// Same conventions as Widgets.hpp: immediate-mode, Props struct + draw function,
// hover/press/alpha are 0..1 values driven by the caller, compute*() helpers
// return hit-test rects. Fully documented in API.md section "Components".

#include <logical-ui/Export.hpp>
#include <logical-ui/Types.hpp>

#include <cairo/cairo.h>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace lui {

// ------------------------------------------------------------------ schemes
LUI_API MaterialColors darkScheme();  // baseline dark (== MaterialColors{})
LUI_API MaterialColors lightScheme(); // matching baseline light
// Convenience: Theme with scheme applied and recomputeColors() already called.
LUI_API Theme makeTheme(bool dark, const ThemeConfig &cfg = ThemeConfig{});

// M3 state-layer opacity: max(0.08*hover, 0.10*press).
LUI_API double stateLayerOpacity(double hover, double press);

// ------------------------------------------------------------------ selection controls
struct CheckboxProps {
  Rect rect{};          // 18x18 box is centered in rect (use 40x40 touch target)
  double checkedT = 0;  // 0 unchecked .. 1 checked (animate)
  bool indeterminate = false;
  bool error = false;
  bool enabled = true;
  double hover = 0, press = 0, alpha = 1;
};
LUI_API void drawCheckbox(cairo_t *cr, const Theme &theme, const CheckboxProps &p);

struct RadioProps {
  Rect rect{};          // 20x20 ring centered in rect (use 40x40 touch target)
  double selectedT = 0; // 0..1
  bool enabled = true;
  double hover = 0, press = 0, alpha = 1;
};
LUI_API void drawRadio(cairo_t *cr, const Theme &theme, const RadioProps &p);

struct SliderProps {
  Rect rect{};           // track spans full rect.w, vertically centered; h >= 44
  double value = 0;      // 0..1
  int steps = 0;         // 0 = continuous; N = N intervals with tick marks
  bool showValueLabel = false; // bubble above handle (show while pressed)
  std::string valueLabel;      // text inside bubble
  bool enabled = true;
  double hover = 0, press = 0, alpha = 1;
};
LUI_API void drawSlider(cairo_t *cr, const Theme &theme, const SliderProps &p);
// Pointer X -> value 0..1 (snapped when steps > 0).
LUI_API double sliderValueAt(const Rect &rect, double pointerX, int steps = 0);

// ------------------------------------------------------------------ progress
struct LinearProgressProps {
  Rect rect{};         // h ~ 4 (flat) or ~10 (wavy)
  double value = 0;    // 0..1 when determinate
  bool indeterminate = false;
  bool wavy = false;   // M3 Expressive wavy active track
  uint64_t nowMs = 0;  // drives indeterminate + wave animation
  double alpha = 1;
};
LUI_API void drawLinearProgress(cairo_t *cr, const Theme &theme,
                                const LinearProgressProps &p);

struct CircularProgressProps {
  double cx = 0, cy = 0;
  double radius = 20;     // to stroke center
  double thickness = 4;
  double value = 0;
  bool indeterminate = false;
  uint64_t nowMs = 0;
  double alpha = 1;
};
LUI_API void drawCircularProgress(cairo_t *cr, const Theme &theme,
                                  const CircularProgressProps &p);

// ------------------------------------------------------------------ buttons
enum class FabSize { Small, Regular, Large, Extended }; // 40, 56, 96, h56 auto-width
enum class FabColor { PrimaryContainer, SecondaryContainer, TertiaryContainer, Surface, Primary };

struct FabProps {
  Rect rect{};
  FabSize size = FabSize::Regular;
  FabColor color = FabColor::PrimaryContainer;
  std::string icon = "add";
  std::string label;      // Extended only
  bool lowered = false;   // smaller shadow
  double hover = 0, press = 0, alpha = 1;
};
// Recommended size for a FAB (label used for Extended).
LUI_API Vec2 fabSize(const Theme &theme, FabSize size, const std::string &label = "");
LUI_API double drawFab(cairo_t *cr, const Theme &theme, const FabProps &p);

enum class IconButtonStyle { Standard, Filled, Tonal, Outlined };
struct StyledIconButtonProps {
  Rect rect{};                // 40x40 recommended
  std::string icon;
  IconButtonStyle style = IconButtonStyle::Standard;
  bool toggleable = false;    // if true, `selected` changes look (and fills icon)
  bool selected = false;
  bool enabled = true;
  double iconSize = 24;
  double hover = 0, press = 0, alpha = 1;
};
LUI_API double drawStyledIconButton(cairo_t *cr, const Theme &theme,
                                    const StyledIconButtonProps &p);

struct SegmentedButtonOption {
  std::string label;
  std::string icon;           // optional; replaced by check when selected & showCheck
  bool selected = false;
  double hover = 0, press = 0;
};
struct SegmentedButtonProps {
  Rect rect{};                // h 40
  std::vector<SegmentedButtonOption> options;
  bool showCheck = true;
  double alpha = 1;
};
LUI_API std::vector<Rect> computeSegmentedButtonRects(const Rect &rect, size_t count);
LUI_API void drawSegmentedButton(cairo_t *cr, const Theme &theme,
                                 const SegmentedButtonProps &p);

// ------------------------------------------------------------------ chips
enum class ChipKind { Assist, Filter, Input, Suggestion };
struct ChipProps {
  Rect rect{};                // h 32; width from measureChipWidth()
  ChipKind kind = ChipKind::Assist;
  std::string label;
  std::string icon;           // leading icon (Filter: replaced by check when selected)
  bool selected = false;      // Filter / Input / Suggestion
  bool closable = false;      // trailing "close" (Input chips)
  bool elevated = false;
  bool enabled = true;
  double hover = 0, press = 0, alpha = 1;
};
LUI_API double measureChipWidth(const Theme &theme, const ChipProps &p);
LUI_API Rect chipCloseRect(const ChipProps &p); // trailing close hit area
LUI_API double drawChip(cairo_t *cr, const Theme &theme, const ChipProps &p);

// Wrap items of given widths into rows (left-to-right, top-to-bottom).
LUI_API std::vector<Rect> layoutFlow(const std::vector<double> &widths, double x,
                                     double y, double maxWidth, double itemH,
                                     double gapX = 8, double gapY = 8);

// ------------------------------------------------------------------ small elements
struct BadgeProps {
  double anchorX = 0, anchorY = 0; // top-right corner of the icon it decorates
  std::string text;                // empty -> 6px dot; "3", "99+" -> large badge
  double alpha = 1;
};
LUI_API void drawBadge(cairo_t *cr, const Theme &theme, const BadgeProps &p);

LUI_API void drawDivider(cairo_t *cr, const Theme &theme, double x, double y,
                         double length, bool vertical = false, double alpha = 1);

struct AvatarProps {
  double cx = 0, cy = 0, size = 40;
  std::string initials;            // used when no image
  cairo_surface_t *image = nullptr;
  Color background{0, 0, 0, 0};    // a == 0 -> primaryContainer
  double alpha = 1;
};
LUI_API void drawAvatar(cairo_t *cr, const Theme &theme, const AvatarProps &p);

struct TooltipProps {
  Rect anchor{};          // element the tooltip points to
  std::string text;
  bool above = true;      // false -> below
  double showAnim = 1;    // 0..1
};
LUI_API Rect drawTooltip(cairo_t *cr, const Theme &theme, const TooltipProps &p);

struct RichTooltipProps {
  Rect anchor{};
  std::string title, text, action; // action = text button label (optional)
  double width = 280;
  bool above = true;
  double showAnim = 1;
  double actionHover = 0, actionPress = 0;
};
struct RichTooltipRects { Rect box{}; Rect action{}; };
LUI_API RichTooltipRects computeRichTooltip(const Theme &theme, const RichTooltipProps &p);
LUI_API void drawRichTooltip(cairo_t *cr, const Theme &theme, const RichTooltipProps &p);

// ------------------------------------------------------------------ containers
enum class CardStyle { Elevated, Filled, Outlined };
struct M3CardProps {
  Rect rect{};
  CardStyle style = CardStyle::Filled;
  double cornerRadius = 12;
  bool interactive = false;   // draws state layer from hover/press
  double hover = 0, press = 0, alpha = 1;
};
LUI_API double drawM3Card(cairo_t *cr, const Theme &theme, const M3CardProps &p);

LUI_API void drawScrim(cairo_t *cr, const Theme &theme, const Rect &viewport, double alpha);

struct DialogProps {
  Rect rect{};                     // from computeDialogRect()
  std::string icon;                // optional hero icon (centers headline)
  std::string headline;
  std::string supportingText;
  std::vector<std::string> buttons;   // right-aligned text buttons, left->right
  std::vector<double> buttonHover, buttonPress; // optional, same size as buttons
  double showAnim = 1;             // 0..1 (scale + fade)
};
LUI_API Rect computeDialogRect(const Theme &theme, const DialogProps &p,
                               double viewportW, double viewportH, double width = 312);
LUI_API std::vector<Rect> computeDialogButtonRects(const Theme &theme, const DialogProps &p);
LUI_API void drawDialog(cairo_t *cr, const Theme &theme, const DialogProps &p);

struct BottomSheetProps {
  Rect rect{};                // final (fully shown) rect, usually anchored to bottom
  double showAnim = 1;        // 0 hidden (slid down) .. 1 shown
  bool dragHandle = true;
};
// Returns the current (animated) rect – draw sheet content inside it.
LUI_API Rect drawBottomSheet(cairo_t *cr, const Theme &theme, const BottomSheetProps &p);

// ------------------------------------------------------------------ lists
enum class ListLeading { None, Icon, Avatar, Checkbox, Radio };
enum class ListTrailing { None, Icon, Text, Switch, Checkbox, Radio };
struct ListItemProps {
  Rect rect{};                 // h from listItemHeight()
  std::string overline, headline, supporting;
  ListLeading leading = ListLeading::None;
  std::string leadingIcon;     // Icon
  std::string avatarInitials;  // Avatar
  ListTrailing trailing = ListTrailing::None;
  std::string trailingIcon, trailingText;
  double controlT = 0;         // state of leading/trailing Switch/Checkbox/Radio 0..1
  bool selected = false;       // secondaryContainer background
  bool divider = false;        // bottom divider
  double hover = 0, press = 0, alpha = 1;
};
LUI_API double listItemHeight(const ListItemProps &p); // 56 / 72 / 88
LUI_API void drawListItem(cairo_t *cr, const Theme &theme, const ListItemProps &p);

// ------------------------------------------------------------------ navigation
enum class AppBarKind { Small, CenterAligned, Medium, Large }; // 64, 64, 112, 152
struct AppBarAction { std::string icon; double hover = 0, press = 0; };
struct TopAppBarProps {
  Rect rect{};                 // h = topAppBarHeight(kind)
  AppBarKind kind = AppBarKind::Small;
  std::string title;
  std::string navIcon = "menu";  // empty -> none
  double navHover = 0, navPress = 0;
  std::vector<AppBarAction> actions;  // right side, max ~3
  double scrolledT = 0;        // 0..1: content scrolled under -> container color
  double alpha = 1;
};
struct TopAppBarRects { Rect nav{}; std::vector<Rect> actions; };
LUI_API double topAppBarHeight(AppBarKind kind);
LUI_API TopAppBarRects computeTopAppBarRects(const Rect &rect, bool hasNav, size_t actionCount);
LUI_API void drawTopAppBar(cairo_t *cr, const Theme &theme, const TopAppBarProps &p);

struct TabItem { std::string label, icon; double hover = 0, press = 0; };
struct TabsProps {
  Rect rect{};                 // h 48 (text) / 64 (icon+text)
  std::vector<TabItem> items;
  size_t selectedIndex = 0;
  double indicatorPos = 0;     // continuous index, animate toward selectedIndex
  bool secondary = false;      // secondary tabs: full-width thin indicator
  double alpha = 1;
};
LUI_API std::vector<Rect> computeTabRects(const Rect &rect, size_t count);
LUI_API void drawTabs(cairo_t *cr, const Theme &theme, const TabsProps &p);

struct NavBarItem {
  std::string icon, label;
  std::string badge;           // "" none, "!" dot, other -> text badge
  double hover = 0, press = 0;
};
struct NavigationBarProps {
  Rect rect{};                 // h 80, bottom of window
  std::vector<NavBarItem> items;
  size_t selectedIndex = 0;
  double indicatorT = 1;       // 0..1 grow animation of selected pill
  double alpha = 1;
};
LUI_API std::vector<Rect> computeNavigationBarRects(const Rect &rect, size_t count);
LUI_API void drawNavigationBar(cairo_t *cr, const Theme &theme, const NavigationBarProps &p);

struct SearchBarProps {
  Rect rect{};                 // h 56
  std::string text;
  std::string placeholder = "Search";
  std::string leadingIcon = "search";
  std::string trailingIcon;    // e.g. "mic"; or avatar-like action
  bool focused = false;
  double caretAlpha = 0;       // caret drawn at end of text
  double hover = 0, press = 0, alpha = 1;
};
LUI_API Rect searchBarTrailingRect(const Rect &rect);
LUI_API void drawSearchBar(cairo_t *cr, const Theme &theme, const SearchBarProps &p);

} // namespace lui

# logical-ui — Full API reference

This document is the **complete, self-sufficient** description of the public API of
`liblogical-ui.so` (v1.0.0, SONAME `liblogical-ui.so.1`). It is written so that a
developer or an AI agent can use the library **without ever reading its sources or
headers**. Every public type, function, field and default value is listed here.

---

## 0. TL;DR

* Pure C++20 library, namespace **`lui`**, rendering with **Cairo + PangoCairo**.
* It is an **immediate-mode drawing toolkit**, not a windowing toolkit: it does
  **not** create windows, does **not** handle input events, does **not** own an event loop.
  You provide a `cairo_t*` (from Wayland SHM buffer, X11, PNG surface — anything) and call
  `lui::draw*()` functions every frame.
* Interaction state (hover/press) and animations are **your** state, passed into
  widgets as `double` values `0..1`. Helpers (`AnimValue`, `SpringValue`,
  `ControlAnimSet`, `RippleOverlay`) are provided to compute those values.
* Styling comes from `lui::Theme` (Material 3 color scheme + rounding + fonts).
* Units: everything is **logical pixels as `double`**; the coordinate system is the one
  currently set on the `cairo_t` (apply `cairo_scale` yourself for HiDPI).
* Time: every time parameter is **`uint64_t nowMs`** — a monotonic millisecond clock you
  supply (e.g. `CLOCK_MONOTONIC`). The library never reads the clock itself.
* Single include: `#include <logical-ui/LogicalUI.hpp>`.
* Not thread-safe: call everything from one (render) thread.

---

## 1. Building & linking

Dependencies: `cairo`, `pangocairo` (pulled in transitively). C++20 compiler.

```bash
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build && sudo cmake --install build
```

Installed files:

| File | Purpose |
|---|---|
| `lib64/liblogical-ui.so.1.0.0` (+ `.so.1`, `.so`) | library |
| `include/logical-ui/*.hpp` | headers |
| `lib64/pkgconfig/logical-ui.pc` | pkg-config |
| `lib64/cmake/logical-ui/` | CMake package (`logical-ui::logical-ui`) |

CMake consumer:

```cmake
find_package(logical-ui 1 REQUIRED)            # or fallback below
target_link_libraries(app PRIVATE logical-ui::logical-ui)

# pkg-config fallback:
find_package(PkgConfig REQUIRED)
pkg_check_modules(LOGICAL_UI REQUIRED IMPORTED_TARGET logical-ui>=1.0)
target_link_libraries(app PRIVATE PkgConfig::LOGICAL_UI)
```

Plain compiler: `c++ -std=c++20 app.cpp $(pkg-config --cflags --libs logical-ui)`

RPM: runtime package `logical-ui`, development package `logical-ui-devel`.

### Headers

| Header | Contents |
|---|---|
| `logical-ui/LogicalUI.hpp` | umbrella — includes everything below |
| `logical-ui/Types.hpp` | `Vec2`, `Rect`, `Color`, easing, `AnimValue`, `SpringSpec`, `SpringValue`, `ControlAnimSet`, `RippleState`, `MaterialColors`, `PanelColors`, `ThemeConfig`, `Theme` |
| `logical-ui/Draw.hpp` | primitives: shapes, shadows, text, icons, images, ripple, UTF-8 helpers |
| `logical-ui/TextLayout.hpp` | `InputTextLayout` (text editor layout: caret, selection, hit-testing) |
| `logical-ui/Widgets.hpp` | Material 3 Expressive widgets (`drawButton`, `drawSwitch`, …) |
| `logical-ui/Markdown.hpp` | `MarkdownDoc` renderer, `markdownToPangoMarkup` |
| `logical-ui/LatexMath.hpp` | LaTeX math layout and rendering |
| `logical-ui/Export.hpp` | `LUI_API` visibility macro (internal use) |

### Runtime font requirements

Fonts are looked up by family name through fontconfig. Defaults in `Theme`:

* `"Google Sans Flex"` — main UI text (any sans works if missing; Pango falls back).
* `"JetBrains Mono, monospace"` — code.
* `"Material Symbols Rounded"` — **required for all icons**. Icons are drawn as
  ligatures: the icon *name* (e.g. `"settings"`, `"arrow_upward"`) is rendered as text in
  this font. Without the font you'll see the literal word instead of the icon.
* `STIX Two Math` / similar is recommended for LaTeX.

---

## 2. Basic types (`Types.hpp`)

### `struct Vec2 { double x = 0, y = 0; }`

### `struct Rect`
```cpp
struct Rect { double x = 0, y = 0, w = 0, h = 0;
  bool contains(double px, double py) const; // inclusive edges
};
```
Use `Rect::contains` for your own hit-testing of widgets.

### `struct Color`
RGBA, each component `0.0..1.0`. Aggregate: `lui::Color{r, g, b, a}` (`a` defaults to 1).

| Member | Description |
|---|---|
| `static Color fromHex(const std::string& hex, double alpha = 1.0)` | `"#RRGGBB"` or `"#AARRGGBB"` (leading `#` optional). For 8-digit form final alpha = `AA * alpha`. Invalid → black with `alpha`. |
| `static double clamp01(double v)` | clamp to `[0,1]` |
| `static Color mix(const Color& c1, const Color& c2, double pct = 0.5)` | `pct*c1 + (1-pct)*c2` (alpha too). **Note: `pct` is the weight of the *first* color.** |
| `static Color transparentize(const Color& c, double percentage = 1.0)` | alpha multiplied by `1 - percentage` (`1.0` → fully transparent) |
| `static Color solveOverlayColor(const Color& base, const Color& target, double opacity)` | color that, blended at `opacity` over `base`, yields `target` |
| `double hslLightness() const` | `(max+min)/2` of RGB |
| `Color withAlpha(double a) const` | copy with replaced alpha |

---

## 3. Animation (`Types.hpp`)

All animation objects are **plain values you own**, header-only (inline). Pattern per frame:

```cpp
uint64_t now = monotonicMs();
bool needsRedraw = anim.update(now);   // advance
double v = anim.value();               // use in drawing
if (needsRedraw || anim.running()) scheduleNextFrame();
```

### `enum class EasingType`
`Linear, OutCubic, InCubic, OutQuad, InQuad, InOutQuad, InOutSine,
ExpressiveEffects /*bezier(.34,.80,.34,1)*/, EmphasizedDecel /*bezier(.05,.7,.1,1)*/`

* `double evalEasing(EasingType, double t)` — `t` clamped to `[0,1]`.
* `double evalCubicBezier(double t, double x1, double y1, double x2, double y2)` — CSS-style cubic-bezier.

### `class AnimValue` — duration + easing tween
| Member | Description |
|---|---|
| `AnimValue()` / `explicit AnimValue(double initial)` | starts at 0 / `initial`, not running |
| `void setImmediate(double v)` | jump, stop |
| `void animateTo(double target, double durationMs, EasingType easing, uint64_t nowMs, double delayMs = 0)` | tween from current value. No-op if already heading to the same target. |
| `void animateFromTo(double from, double to, double durationMs, EasingType, uint64_t nowMs, double delayMs = 0)` | restart from `from` |
| `bool update(uint64_t nowMs)` | advance; returns `true` if value changed / still running (also `true` while waiting in delay) |
| `double value() const`, `double target() const`, `bool running() const` | |

Default duration 160 ms, easing `OutCubic`.

### `struct SpringSpec` — spring parameters
Fields: `stiffness = 380`, `dampingRatio = 0.80`, `posEps = 0.001`, `velEps = 0.005`
(settle thresholds). Presets (all `static constexpr SpringSpec`):

| Preset | stiffness | damping | eps (pos/vel) | Use for |
|---|---|---|---|---|
| `SpatialFast()` | 800 | 0.60 | 0.001/0.005 | press, small bouncy moves (0..1 values) |
| `SpatialDefault()` | 380 | 0.80 | 0.001/0.005 | general position/scale 0..1 |
| `SpatialSlow()` | 200 | 0.80 | 0.001/0.005 | large slow moves |
| `EffectsFast()` | 3800 | 1.0 | 0.001/0.005 | hover, color/opacity (no overshoot) |
| `EffectsDefault()` | 1600 | 1.0 | 0.001/0.005 | fades |
| `EffectsSlow()` | 800 | 1.0 | 0.001/0.005 | slow fades |
| `DismissFast()` | 1100 | 1.0 | 0.002/0.01 | dismiss |
| `PixelFast()` | 520 | 0.84 | 0.15/1.5 | values in **pixels** (scroll, heights) |
| `PixelDefault()` | 380 | 0.84 | 0.15/1.5 | pixels |
| `PixelSmooth()` | 260 | 1.0 | 0.15/1.5 | pixels, no overshoot |
| `CaretGlide()` | 18000 | 1.0 | 0.25/2.5 | text caret x/y in pixels |
| `SheetEnter()` / `SheetEnterResponse()` | 500/420 | 0.80/0.82 | | panel open |
| `SheetExit()` / `SheetExitResponse()` | 780/1250 | 1.0 | | panel close |

Rule: use `Spatial*`/`Effects*` for normalized `0..1` values, `Pixel*` for pixel values
(their epsilons are larger).

### `class SpringValue` — analytic damped spring (frame-rate independent)
| Member | Description |
|---|---|
| `SpringValue()` / `explicit SpringValue(double initial)` | |
| `void setImmediate(double v)` | jump, zero velocity, stop |
| `void animateTo(double target, SpringSpec spec, uint64_t nowMs)` | retarget, **keeps current velocity** (smooth interruption) |
| `void animateFromTo(double from, double to, SpringSpec spec, uint64_t nowMs, double initialVel = 0)` | restart |
| `void impulse(double deltaVel, uint64_t nowMs)` | add velocity (e.g. fling) |
| `void stepDeltaSec(double dtSec)` | advance by dt without moving the internal clock |
| `bool update(uint64_t nowMs)` | advance (dt capped at 50 ms); returns `true` while moving |
| `value()`, `target()`, `velocity()`, `running()` | |

Values may overshoot (`dampingRatio < 1`) — e.g. a 0..1 spring may briefly be 1.08.
Widgets clamp where needed.

### `struct ControlAnim { SpringValue hover{0}, press{0}; }`

### `class ControlAnimSet` — hover/press springs for many controls by integer id
Give every interactive control a unique **non-zero** `int id` (0 = "nothing").

| Member | Description |
|---|---|
| `void setHovered(int id, uint64_t nowMs)` | call on pointer motion with the id under the pointer (0 if none) |
| `void setPressed(int id, bool pressed, uint64_t nowMs)` | on button down (`true`) / up (`false`) |
| `void onPointerLeave(uint64_t nowMs)` | pointer left the surface: everything animates back to 0 |
| `bool tick(uint64_t nowMs, bool active = true)` | advance all springs; returns `true` if anything changed. `active=false` animates everything to 0 (e.g. window unfocused). Settled entries are garbage-collected. |
| `bool running() const` | any spring still moving |
| `double hover(int id) const` | `0..1` (clamped) — pass into widget `hover` |
| `double press(int id) const` | `-0.25..1.25` — pass into widget `press` |
| `int hoveredId() const`, `int pressedId() const` | |
| `bool pointerDown() const`, `void setPointerDown(bool)`, `void resetPointerState()` | |
| `const ControlAnim* find(int id) const`, `ControlAnim& ensure(int id)` | raw access |
| `void clear()` | drop all |

Hover springs use `EffectsFast`, press springs `SpatialFast`.

### `struct RippleState` (low level) and `class RippleOverlay` (recommended)
`RippleState`: `AnimValue radius, opacity; double cx, cy;`
`trigger(localX, localY, maxRadius, nowMs)` (340 ms grow, opacity 0.18), `release(nowMs)`
(fade 240 ms), `update(nowMs)`, `running()`. Draw with `drawRipple` (see §4).

`RippleOverlay` (in `Draw.hpp`) — ripple + its target rect + tint:

| Member | Description |
|---|---|
| `void trigger(const Rect& target, double cornerRadius, double pointerX, double pointerY, const Color& tint, uint64_t nowMs)` | start at pointer (absolute coords) |
| `void release(uint64_t nowMs)` | on button up |
| `bool update(uint64_t nowMs)` | advance; `true` if changed |
| `bool running() const`, `bool active() const` | `active` = visible |
| `void draw(cairo_t*) const` | draws clipped to target rounded rect |
| `void clear()` | |
| `rect()`, `cornerRadius()`, `tint()` | |

Tip: most `draw*` widget functions **return the corner radius they actually used** —
pass that as `cornerRadius` to `RippleOverlay::trigger` so the ripple matches the shape.

---

## 4. Theme (`Types.hpp`)

### `struct MaterialColors` — raw Material 3 scheme (defaults = dark indigo scheme)
`bool darkmode = true;` plus `Color` fields (default hex in brackets):

`m3background (#121318)`, `m3onBackground (#e3e1e9)`, `m3surface (#121318)`,
`m3surfaceBright (#38393f)`, `m3surfaceContainerLowest (#0d0e13)`,
`m3surfaceContainerLow (#1b1b21)`, `m3surfaceContainer (#1f1f25)`,
`m3surfaceContainerHigh (#292a2f)`, `m3surfaceContainerHighest (#34343a)`,
`m3onSurface (#e3e1e9)`, `m3onSurfaceVariant (#c6c5d0)`, `m3inverseSurface (#e3e1e9)`,
`m3inverseOnSurface (#303036)`, `m3outline (#90909a)`, `m3outlineVariant (#45464f)`,
`m3shadow (#000000)`, `m3primary (#b9c3ff)`, `m3onPrimary (#212c61)`,
`m3primaryContainer (#384379)`, `m3onPrimaryContainer (#dde1ff)`,
`m3secondary (#c3c5dd)`, `m3onSecondary (#2c2f42)`, `m3secondaryContainer (#424659)`,
`m3onSecondaryContainer (#dfe1f9)`, `m3tertiary (#e5bad8)`, `m3onTertiary (#44263e)`,
`m3tertiaryContainer (#5c3c55)`, `m3onTertiaryContainer (#ffd7f3)`, `m3error (#ffb4ab)`,
`m3onError (#690005)`, `m3errorContainer (#93000a)`, `m3onErrorContainer (#ffdad6)`.

These names match matugen / Material Color Utilities output, so you can fill them from a
generated scheme JSON with `Color::fromHex`.

### `struct PanelColors` — derived semantic colors (computed by `recomputeColors`)
| Field | Derived from |
|---|---|
| `colSubtext` | `m3outline` |
| `colLayer0Base` | background lightly tinted with primary (`mix(bg, primary, 0.99)` if `extraBackgroundTint`) |
| `colLayer0` | `colLayer0Base` with background transparency applied — **window background** |
| `colOnLayer0` | `m3onBackground` — main text |
| `colLayer0Border` | `mix(outlineVariant, layer0Base, 0.55)` — window border |
| `colLayer1Base` / `colLayer1` | `surfaceContainerLow` (layer1 = overlay-solved with content transparency) — cards |
| `colOnLayer1` | `m3onSurfaceVariant` |
| `colLayer1Hover`, `colLayer1Active` | layer1 mixed 10% / 18% toward onLayer0 |
| `colLayer2Base`, `colLayer2` | `surfaceContainer` |
| `colPrimary`, `colOnPrimary` | primary |
| `colPrimaryHover`, `colPrimaryActive` | primary mixed 12% / 24% toward onLayer0 |
| `colSecondaryContainer`, `colOnSecondaryContainer` | secondary container |
| `colOnSurfaceVariant` | |
| `colTooltip`, `colOnTooltip` | inverse surface / inverse on surface |
| `colShadow` | `m3shadow` at 35% alpha |
| `colOutlineVariant`, `colError` | |
| `colCodeBg` | dark: `surfaceContainerHighest`, light: `surfaceContainerHigh` |

### `struct ThemeConfig`
| Field | Default | Meaning |
|---|---|---|
| `extraBackgroundTint` | `true` | tint layer0 with 1% primary |
| `transparencyEnable` | `false` | enable translucent background |
| `transparencyAutomatic` | `true` | derive transparency from wallpaper vibrancy |
| `backgroundTransparency` | `0.11` | manual bg transparency (if not automatic) |
| `contentTransparency` | `0.57` | manual content transparency (if not automatic; automatic = 0.88) |
| `fontMain` | `"Google Sans Flex"` | copied into `Theme::fontMain` |

### `struct Theme`
| Field | Default |
|---|---|
| `MaterialColors m3` | dark scheme |
| `PanelColors colors` | **zero (transparent black) until `recomputeColors` is called!** |
| `roundingVerySmall / Small / Normal / Large / Full` | `8 / 12 / 18 / 24 / 9999` |
| `fontSmallest / Smaller / Small / Normal / Larger` | `11 / 12.5 / 13.5 / 14.5 / 16.5` px |
| `fontMain` | `"Google Sans Flex"` |
| `fontMono` | `"JetBrains Mono, monospace"` |
| `fontIconMaterial` | `"Material Symbols Rounded"` |

`void recomputeColors(const ThemeConfig& cfg, double wallpaperVibrancy = 0.3)` —
sets `m3.darkmode` from background lightness, fills `colors`, sets `fontMain`.

> **Always call `theme.recomputeColors(ThemeConfig{})` after creating a Theme or changing
> `m3`**, otherwise all `colors.*` are transparent.

```cpp
lui::Theme theme;                       // dark defaults
theme.m3.m3primary = lui::Color::fromHex("#ffb59a");   // optional customization
theme.recomputeColors(lui::ThemeConfig{});
```

Widgets read colors from both `theme.m3.*` and `theme.colors.*`, and fonts from
`theme.fontMain` / `theme.fontIconMaterial`.

---

## 5. Drawing primitives (`Draw.hpp`)

All functions take `cairo_t* cr` and draw in its current user space. They save/restore
Cairo state themselves (your source/path/clip are not leaked). Fully transparent colors /
zero sizes are no-ops.

### Shapes
| Function | Description |
|---|---|
| `void setColor(cairo_t*, const Color& c, double extraAlpha = 1.0)` | `cairo_set_source_rgba` with `c.a * extraAlpha` |
| `void roundedRectPath(cairo_t*, double x, double y, double w, double h, double radius)` | **only builds a path** (new sub-path); radius clamped to `min(w,h)/2`. Use for your own fill/clip. |
| `void drawRoundedRect(cairo_t*, x, y, w, h, radius, const Color& fill, const Color& border = {0,0,0,0}, double borderWidth = 0)` | fill + optional inner stroke |
| `void drawSoftShadow(cairo_t*, x, y, w, h, radius, const Color& baseShadowColor, double spread = 8, double offsetY = 2)` | multi-layer blurred-looking shadow around a rounded rect; draw **before** the shape |
| `void drawTopSpecularRim(cairo_t*, x, y, w, h, radius, bool darkmode, double alpha = 1)` | subtle highlight line on top edge (glass look) |
| `void drawAuraBorder(cairo_t*, x, y, w, h, radius, double phaseRad, double intensity, const Theme&)` | animated gradient glow border (AI "thinking" aura). Animate `phaseRad` over time (e.g. `now*0.002`), `intensity 0..1` fades it |
| `void drawExpressiveLoadingIndicator(cairo_t*, double cx, double cy, double radius, uint64_t nowMs, const Color& containerColor, const Color& shapeColor, double alpha = 1)` | M3 Expressive morphing-shape loading indicator, animated by `nowMs` (keep redrawing while visible) |
| `void drawVerticalFadeEdge(cairo_t*, x, y, w, double fadeH, const Color& bgColor, bool isTop, double alpha = 1)` | gradient from `bgColor` to transparent, for scroll-area edges. `isTop=true`: opaque at `y`, fading downward; `false`: opaque at `y+fadeH` |
| `void drawScrollbar(cairo_t*, double x, double trackTop, double trackHeight, double scrollY, double maxScrollY, double viewportH, const Color& thumbColor, double alpha = 1, double width = 3.5, double minThumbH = 14)` | thin pill scrollbar; nothing drawn when `maxScrollY <= 0` |
| `double caretBlinkAlpha(uint64_t nowMs, uint64_t originMs)` | smooth caret blink `0..1`; set `originMs` = time of last keystroke to keep caret solid while typing |

### Text
`weight` is a CSS/Pango weight (100..1000; 400 regular, 450 default, 500 medium, 700 bold).
`fontFamily` is a Pango family list (`"Google Sans Flex"`, `"A, B, sans"`).
Text is UTF-8.

| Function | Description |
|---|---|
| `Vec2 measureText(cairo_t*, const std::string& text, const std::string& fontFamily, double fontSizePx, int weight = 450)` | single-line size (w, h) |
| `Vec2 measureTextWrapped(const std::string& text, const std::string& fontFamily, double fontSizePx, double maxWidth, int weight = 450, bool isMarkup = false)` | size when word-wrapped to `maxWidth`; `isMarkup=true` parses Pango markup. No `cairo_t` needed |
| `void drawText(cairo_t*, const std::string& text, const std::string& fontFamily, double fontSizePx, const Color& color, double x, double y, double w, double h, TextAlign align = TextAlign::Left, bool elideMiddle = false, int weight = 450, int maxLines = 1, bool wrap = false)` | plain text in box `(x,y,w,h)`. If `h > 0 && !wrap` → **vertically centered** in `h`; otherwise top at `y`. Ellipsizes at end when too wide (middle if `elideMiddle`). `wrap=true` + `maxLines` for multi-line |
| `double drawMarkupText(cairo_t*, const std::string& markup, const std::string& fontFamily, double fontSizePx, const Color& color, double x, double y, double w, int weight = 450)` | **Pango markup**, word-wrapped to width `w`, top at `y`. **Returns drawn height** (0 if empty) |
| `enum class TextAlign { Left, Center, Right }` | |
| `std::string escapePangoMarkup(const std::string& s)` | escape `& < > " '` — use whenever inserting user text into markup |

### Icons & images
| Function | Description |
|---|---|
| `void drawMaterialSymbol(cairo_t*, const std::string& symbolName, double iconSizePx, const Color& color, double centerX, double centerY, bool filled = false)` | Material Symbols Rounded glyph by ligature name (`"home"`, `"close"`, `"send"`, `"content_copy"`, …), **centered** on `(centerX, centerY)`. `filled` = FILL axis 1. Glyph masks are cached |
| `void drawSurfaceScaled(cairo_t*, cairo_surface_t* surf, double x, double y, double w, double h, double radius = 0, double alpha = 1)` | draw an image surface scaled to cover `(x,y,w,h)` with optional rounded clip. You own `surf` |
| `void drawRipple(cairo_t*, const Rect& r, double cornerRadius, const RippleState& rp, const Color& tint)` | draw `RippleState` clipped to rounded `r`; `rp.cx/cy` are **local to r** |

### UTF-8 / editing helpers (byte offsets into UTF-8 `std::string`)
| Function | Returns |
|---|---|
| `std::string sanitizeUtf8(const std::string&)` | input with invalid sequences replaced/removed (safe for Pango) |
| `size_t utf8SnapBack(const std::string& s, size_t pos)` | `pos` moved back to a codepoint start |
| `size_t utf8PrevChar(s, pos)` / `utf8NextChar(s, pos)` | previous/next codepoint boundary |
| `size_t utf8PrevWord(s, pos)` / `utf8NextWord(s, pos)` | Ctrl+Left / Ctrl+Right target |
| `std::pair<size_t,size_t> utf8WordBoundsAt(s, pos)` | `[start, end)` of the word at `pos` (double-click select) |

### Caches
`void clearRenderCaches()` — frees cached icon masks and font descriptions. Call at shutdown
or after changing fonts. (Also see `clearLatexMathCaches()`.)

---

## 6. Text editing layout (`TextLayout.hpp`)

### `class InputTextLayout`
Pango layout wrapper for implementing text fields / multi-line editors. Move-only.
Re-layouts only when inputs change (cheap to call `update` every frame).

| Member | Description |
|---|---|
| `void update(const std::string& text, const std::string& fontFamily, double fontSizePx, double maxWidth, int weight = 450, bool multiline = true, double spacingPx = 3.0)` | (re)layout. `multiline=true`: wraps at `maxWidth`, honours `\n`; `false`: single line, no wrap. `spacingPx` = extra line spacing |
| `void clear()` | release |
| `double totalWidth() const`, `double totalHeight() const`, `double lineHeight() const` | metrics (lineHeight default 21) |
| `Rect caretRect(size_t byteIndex) const` | caret rect in **layout-local** coords |
| `std::vector<Rect> selectionRects(size_t selStart, size_t selEnd) const` | highlight rects (local) per visual line |
| `size_t hitTest(double localX, double localY) const` | byte index nearest to a point (local) — for clicks/drags |
| `size_t moveVertically(size_t byteIndex, int deltaLines, double preferredX) const` | Up/Down arrow navigation (keep `preferredX` across moves) |
| `std::pair<size_t,size_t> visualLineBounds(size_t byteIndex) const` | Home/End of the visual (wrapped) line |
| `void draw(cairo_t*, double x, double y, const Color& color) const` | draw text with top-left at `(x,y)` |

Local coordinates = relative to the `(x,y)` you pass to `draw`.

---

## 7. Widgets (`Widgets.hpp`)

### Common conventions
* Each widget = a `XxxProps` struct + `drawXxx(cr, theme, props)`. Fill the struct every
  frame (designated initializers work well).
* `rect` — where to draw. Layout is your job (some widgets have `compute*` helpers).
* `hover` `0..1`, `press` `0..1` (may overshoot) — usually `anims.hover(id)` /
  `anims.press(id)` from `ControlAnimSet`. Press gives the M3E "squish" (shape morph /
  scale), hover gives the state layer.
* `alpha` `0..1` — overall opacity multiplier (for fades).
* Functions returning `double` return the **effective corner radius** used (for ripples).
* Widgets draw only; hit-test with `props.rect.contains(px, py)` (or the computed rects).

### Card
```cpp
struct CardProps {
  Rect rect{}; double cornerRadius = 24.0;
  Color background{}; Color borderColor{0,0,0,0}; double borderWidth = 1.0;
  Color shadowColor{0,0,0,0}; double shadowSpread = 14.0; double shadowOffsetY = 4.0;
  bool darkmode = true; bool specularRim = true; double alpha = 1.0;
};
void drawCard(cairo_t*, const CardProps&);   // note: no Theme parameter
```
Shadow (if `shadowColor.a > 0`) + fill + border + top specular rim. Typical:
`{.rect=r, .background=theme.colors.colLayer0, .borderColor=theme.colors.colLayer0Border, .shadowColor=theme.colors.colShadow, .darkmode=theme.m3.darkmode}`.

### Button
```cpp
enum class ButtonStyle { Filled, Tonal, Outlined, Text };
struct ButtonProps {
  Rect rect{}; std::string label; std::string icon;   // icon optional (leading)
  ButtonStyle style = ButtonStyle::Filled;
  double hover = 0, press = 0, alpha = 1;
  double fontSize = 14.0, iconSize = 18.0; int fontWeight = 500;
  double maxSquircleRadius = 12.0;   // corner radius when pressed (full pill at rest)
  bool iconFilled = false;
};
double drawButton(cairo_t*, const Theme&, const ButtonProps&);
```
Filled = primary/onPrimary; Tonal = secondaryContainer; Outlined = outline border;
Text = no container. Content (icon + label) is centered. Pill-shaped; morphs toward
`maxSquircleRadius` on press. Recommended height 40.

### Icon button
```cpp
struct IconButtonProps {
  Rect rect{}; std::string icon;
  Color iconColor{}; bool useThemeIconColor = false;  // true → theme picks icon color
  double iconSize = 18.0; bool filled = false;
  double activeFrac = 0.0;   // 0..1 "selected/toggled" state: filled primary container
  double hover = 0, press = 0, alpha = 1;
};
double drawIconButton(cairo_t*, const Theme&, const IconButtonProps&);
```
Circular (rect.h/2 radius at rest). If `useThemeIconColor=false` you **must** set `iconColor`.

### Morphing FAB (send/stop button)
```cpp
struct MorphFabProps {
  Rect rect{}; std::string idleIcon = "arrow_upward"; std::string activeIcon = "stop";
  double readyFrac = 0.0;    // 0 = disabled look (e.g. empty input), 1 = enabled/primary
  double activeFrac = 0.0;   // 0 = idleIcon, 1 = activeIcon (e.g. generating) — crossfades & morphs shape
  double hover = 0, press = 0, alpha = 1;
  double iconSize = 18.0; double morphCornerRadius = 11.0;  // corner radius in active state
};
double drawMorphFab(cairo_t*, const Theme&, const MorphFabProps&);
```
Animate `readyFrac`/`activeFrac` with springs.

### Dropdown trigger + Menu
```cpp
struct DropdownTriggerProps {
  Rect rect{}; std::string label; std::string leadingIcon = "auto_awesome";
  double openFrac = 0.0;          // 0..1 menu open: highlights the trigger
  double chevronProgress = 0.0;   // 0..1 rotates chevron 0..180°
  double hover = 0, press = 0, alpha = 1;
};
double drawDropdownTrigger(cairo_t*, const Theme&, const DropdownTriggerProps&);

struct MenuItem { std::string label, subtitle; bool selected = false; double hover = 0, press = 0; };
struct MenuProps {
  Rect rect{}; std::vector<Rect> itemRects; std::vector<MenuItem> items;
  std::string emptyText;           // shown when items empty
  double openAlpha = 1.0;          // 0..1 open animation (fade + 10px slide + scale)
  bool darkmode = true; bool openUpward = true;
};
Rect computeMenuLayout(const Rect& anchor, size_t itemCount, double width, double itemHeight,
                       bool openUpward, std::vector<Rect>& outItemRects,
                       double padding = 6.0, double gapY = 8.0);
void drawMenu(cairo_t*, const Theme&, const MenuProps&);
```
`computeMenuLayout` returns the menu rect (aligned to `anchor.x`, placed `gapY` above
anchor if `openUpward`, else below) and fills `outItemRects` (use for hit-testing items and
pass into `MenuProps::itemRects`). `selected` items show a check / highlighted state.

### Segmented bar (tabs with sliding indicator)
```cpp
struct SegmentedOption { std::string key, label; double hover = 0, press = 0; };
struct SegmentedBarProps {
  Rect rect{}; std::vector<SegmentedOption> options; size_t selectedIndex = 0;
  double indicatorPos = 0.0;   // continuous index of the indicator (animate toward selectedIndex)
  double alpha = 1.0;
};
std::vector<Rect> computeSegmentedBarRects(const Rect& barRect, size_t count); // equal segments
void drawSegmentedBar(cairo_t*, const Theme&, const SegmentedBarProps&);
```
`indicatorPos` is a float index, e.g. spring it from 0 to 2 — indicator slides between segments.

### Toggle pill (icon/label segmented toggle)
```cpp
struct TogglePillOption { std::string icon, label; double hover = 0, press = 0; };
struct TogglePillProps {
  Rect rect{}; std::vector<Rect> segmentRects; std::vector<TogglePillOption> options;
  size_t activeIndex = 0;
  double slideFrac = 0.0;     // continuous index of the active thumb (0..n-1), animate it
  bool iconsOnly = false; double alpha = 1.0;
};
std::vector<Rect> computeTogglePillRects(const Rect& pillRect, size_t count, double inset = 2.0);
void drawTogglePill(cairo_t*, const Theme&, const TogglePillProps&);
```

### Switch
```cpp
struct SwitchProps { Rect rect{}; double posT = 0, colorT = 0, press = 0, alpha = 1; };
struct SwitchRowProps {
  Rect rect{}; std::string title, subtitle;
  double posT = 0, colorT = 0, hover = 0, press = 0, alpha = 1;
};
void   drawSwitch(cairo_t*, const Theme&, const SwitchProps&);
double drawSwitchRow(cairo_t*, const Theme&, const SwitchRowProps&);
```
`posT` = thumb position 0 (off) .. 1 (on), may overshoot (spring with `SpatialFast`);
`colorT` = track color 0..1 (spring with `EffectsFast`). Both → 1 when on.
M3 switch size: 52×32. `drawSwitchRow` draws a full-width settings row: title,
optional subtitle, switch on the right, row hover background; whole row is the hit area.

### Stepper row (− value +)
```cpp
struct StepperRowLayout { Rect rowRect{}, minusRect{}, valueRect{}, plusRect{}; };
struct StepperRowProps {
  StepperRowLayout layout{}; std::string title, valueText;
  double minusHover = 0, minusPress = 0, plusHover = 0, plusPress = 0, alpha = 1;
};
StepperRowLayout computeStepperRowLayout(double x, double y, double w, double h = 54.0);
void drawStepperRow(cairo_t*, const Theme&, const StepperRowProps&);
```
Hit-test `minusRect` / `plusRect` yourself and change the value.

### Text field
```cpp
struct TextFieldProps {
  Rect rect{}; std::string label;        // label above / inside
  std::string displayText;               // text to show (e.g. masked "••••" for passwords)
  std::string placeholder;               // shown when displayText empty
  bool focused = false;                  // focus outline (primary)
  InputTextLayout* layout = nullptr;     // REQUIRED for text/caret: you own it; library calls update() with displayText
  double scrollX = 0.0;                  // horizontal scroll in px (keep caret visible)
  size_t caretDisplayPos = 0;            // caret byte index into displayText
  bool hasSelection = false; size_t selStartDisplay = 0, selEndDisplay = 0;
  double caretAlpha = 0.0;               // e.g. focused ? caretBlinkAlpha(now, lastKeyMs) : 0
  double alpha = 1.0;
};
void drawTextField(cairo_t*, const Theme&, const TextFieldProps&);
```
Single-line. Keyboard input, clipboard, IME are **yours**: keep a `std::string` + caret
index, use the `utf8*` helpers and `layout->hitTest` for clicks. Caret is drawn only when
there is no selection.

### Navigation rail
```cpp
struct NavRailItem { std::string icon, label; bool active = false; double hover = 0, press = 0; };
struct NavRailItemRects { Rect hitRect{}, pillRect{}; double labelY = 0; };
struct NavRailProps {
  double width = 88, height = 600, startY = 78, itemPitch = 74;
  double activePillY = 78;     // animated Y of the active indicator pill (spring it to the active item's pill y); <1 → startY
  std::vector<NavRailItem> items; double alpha = 1;
};
std::vector<NavRailItemRects> computeNavRailRects(double width, double startY, size_t itemCount, double itemPitch = 74);
void drawNavRail(cairo_t*, const Theme&, const NavRailProps&);
```
Drawn at x=0 (left edge); translate the `cairo_t` to move it. Active item gets filled icon
and pill.

### Snackbar
```cpp
struct SnackbarProps { Rect rect{}; std::string text; bool isError = false; double showAnim = 0; };
void drawSnackbar(cairo_t*, const Theme&, const SnackbarProps&);
```
`showAnim` 0..1: slides up 20px and fades in. Nothing drawn when `showAnim <= 0.01` or text empty.
Auto-hide timing is yours.

### List row (e.g. chat history)
```cpp
struct ListRowProps {
  Rect rect{}; std::string title;
  std::string trailingText; double trailingWidth = 0;   // right-aligned text (e.g. date), give its width (measureText)
  std::string icon = "chat_bubble_outline", activeIcon = "chat_bubble";
  bool active = false; double hover = 0, press = 0, alpha = 1;
};
double drawListRow(cairo_t*, const Theme&, const ListRowProps&);
```

### Action card (suggestion chip / card)
```cpp
struct ActionCardProps {
  Rect rect{}; std::string label;
  double textHeight = 0;        // height of wrapped label (measureTextWrapped) for vertical centering
  bool singleCol = true;        // true: icon at right, text left; false: grid-card layout
  std::string icon = "subdirectory_arrow_right";
  double hover = 0, press = 0, alpha = 1;
};
double drawActionCard(cairo_t*, const Theme&, const ActionCardProps&);
```

---

## 8. Markdown (`Markdown.hpp`)

### `class MarkdownDoc` — cached block renderer (recommended)
Move-only. Designed for **streaming** text (LLM output): call `update` with the growing
string every frame; unchanged blocks are reused, so it's cheap.

| Member | Description |
|---|---|
| `void update(const std::string& md, double width, const Theme& theme, double baseFontSize = 14.5)` | parse + lay out to `width`. Re-layouts only if md/width/theme/font changed |
| `double totalHeight() const` | full height in px (use for scroll extents) |
| `bool empty() const` | |
| `void draw(cairo_t*, double x, double y, double visibleTop, double visibleBottom, const Theme&, double alpha = 1) const` | draw with top-left at `(x,y)`. Blocks outside `[visibleTop, visibleBottom]` (same coord space as `y`) are skipped — pass your viewport for virtualization, or `-1e9, 1e9` to draw all |
| `void clear()` | free layouts |

Supported syntax: ATX headings `#`..`####`; paragraphs; `**bold**`, `*italic*` / `_italic_`,
`***bold italic***`, `~~strike~~`, `` `inline code` ``, links (rendered styled);
fenced code blocks ` ``` lang ` (monospace on `colCodeBg`, incomplete fences OK while
streaming); bullet `-`/`*`/`+` and numbered lists (nesting depth 0..3); `>` block quotes;
`---` thematic breaks; GFM pipe tables; math: inline `$...$` / `\(...\)`, display
`$$...$$` / `\[...\]` (rendered by the LaTeX engine).

`struct MarkdownBlock` is exposed only as an implementation detail of `MarkdownDoc`
(kinds: `Paragraph, Heading, CodeBlock, MathBlock, ListItem, BlockQuote, ThematicBreak, Table`);
you never need to create it.

### `std::string markdownToPangoMarkup(const std::string& md, const Theme&)`
Converts Markdown to a single Pango markup string (no tables/display math layout) for use
with `drawMarkupText` / `measureTextWrapped(..., isMarkup=true)`. Simpler but less capable
than `MarkdownDoc`.

---

## 9. LaTeX math (`LatexMath.hpp`)

```cpp
struct MathLayout {
  double width, ascent, descent;   // px, already scaled
  double scale;                    // <= 1.0 auto-shrink to fit maxWidth
  double totalHeight() const;      // ascent + descent
  /* opaque impl */
};
std::shared_ptr<MathLayout> layoutLatexMath(const std::string& tex, double fontSizePx,
                                            bool displayMode, double maxWidth = 0.0);
void drawMathLayout(cairo_t*, const MathLayout&, double x, double baselineY, const Color&);
std::string latexInlineToFallbackMarkup(const std::string& tex);
void clearLatexMathCaches();
```
* `tex` without delimiters (`"\\frac{a}{b}"`, not `"$...$"`).
* `displayMode=true` → display style (big operators, limits above/below).
* `maxWidth > 0` → shrinks (`scale`) to fit. `0` = no limit.
* Never throws or hangs on incomplete/invalid LaTeX (safe for streaming).
* Supports common TeX math: fractions, roots, sub/superscripts, Greek, operators,
  `\sum \int \lim`, matrices/environments, accents, `\left \right`, `\text{}`, etc.
* `drawMathLayout` places the **baseline** at `baselineY`; top = `baselineY - ascent`.
* `latexInlineToFallbackMarkup` — LaTeX → Unicode Pango markup (e.g. `x^2` → `x²`) for
  places where only markup text is possible.
* Layouts can be cached by you (shared_ptr) and redrawn freely.

---

## 10. Complete examples

### 10.1 Render a PNG (no window)

```cpp
#include <logical-ui/LogicalUI.hpp>
#include <cairo/cairo.h>

int main() {
  lui::Theme theme;
  theme.recomputeColors(lui::ThemeConfig{});

  auto *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 480, 320);
  cairo_t *cr = cairo_create(surf);

  lui::setColor(cr, theme.colors.colLayer0);
  cairo_paint(cr);

  lui::drawCard(cr, {.rect = {20, 20, 440, 280},
                     .background = theme.colors.colLayer1,
                     .borderColor = theme.colors.colLayer0Border,
                     .shadowColor = theme.colors.colShadow,
                     .darkmode = theme.m3.darkmode});

  lui::drawText(cr, "Settings", theme.fontMain, theme.fontLarger,
                theme.colors.colOnLayer0, 40, 36, 400, 28,
                lui::TextAlign::Left, false, 600);

  lui::drawSwitchRow(cr, theme, {.rect = {32, 76, 416, 56},
                                 .title = "Keep alive",
                                 .subtitle = "Stay resident in background",
                                 .posT = 1.0, .colorT = 1.0});

  lui::drawButton(cr, theme, {.rect = {300, 240, 140, 40},
                              .label = "Save", .icon = "check"});

  lui::MarkdownDoc md;
  md.update("**Hello** `world`: $e^{i\\pi}+1=0$", 400, theme);
  md.draw(cr, 40, 150, -1e9, 1e9, theme);

  cairo_surface_write_to_png(surf, "out.png");
  cairo_destroy(cr);
  cairo_surface_destroy(surf);
  lui::clearRenderCaches();
  lui::clearLatexMathCaches();
}
```

### 10.2 Interactive loop skeleton (any windowing backend)

```cpp
enum Id { kSave = 1, kToggle = 2 };

struct App {
  lui::Theme theme;
  lui::ControlAnimSet anims;
  lui::RippleOverlay ripple;
  lui::SpringValue togglePos{0.0}, toggleColor{0.0};
  bool on = false;
  lui::Rect saveRect{300, 240, 140, 40}, toggleRect{32, 76, 416, 56};
  double lastSaveRadius = 20;

  int hit(double x, double y) {
    if (saveRect.contains(x, y)) return kSave;
    if (toggleRect.contains(x, y)) return kToggle;
    return 0;
  }
  // --- input (call from your backend) ---
  void onMotion(double x, double y, uint64_t now) { anims.setHovered(hit(x, y), now); }
  void onLeave(uint64_t now) { anims.onPointerLeave(now); }
  void onDown(double x, double y, uint64_t now) {
    int id = hit(x, y);
    anims.setPressed(id, true, now);
    if (id == kSave)
      ripple.trigger(saveRect, lastSaveRadius, x, y, theme.colors.colOnPrimary, now);
  }
  void onUp(double x, double y, uint64_t now) {
    int id = hit(x, y);
    if (id && id == anims.pressedId()) {
      if (id == kToggle) {
        on = !on;
        togglePos.animateTo(on ? 1 : 0, lui::SpringSpec::SpatialFast(), now);
        toggleColor.animateTo(on ? 1 : 0, lui::SpringSpec::EffectsFast(), now);
      }
      if (id == kSave) { /* do save */ }
    }
    anims.setPressed(id, false, now);
    ripple.release(now);
  }
  // --- frame ---
  bool frame(cairo_t *cr, uint64_t now) {          // returns true if another frame is needed
    bool dirty = anims.tick(now);
    dirty |= togglePos.update(now);
    dirty |= toggleColor.update(now);
    dirty |= ripple.update(now);

    lui::setColor(cr, theme.colors.colLayer0);
    cairo_paint(cr);
    lui::drawSwitchRow(cr, theme, {.rect = toggleRect, .title = "Enabled",
        .posT = togglePos.value(), .colorT = toggleColor.value(),
        .hover = anims.hover(kToggle), .press = anims.press(kToggle)});
    lui::ButtonProps bp{.rect = saveRect, .label = "Save"};
    bp.hover = anims.hover(kSave); bp.press = anims.press(kSave);
    lastSaveRadius = lui::drawButton(cr, theme, bp);
    ripple.draw(cr);

    return dirty || anims.running() || togglePos.running() || ripple.running();
  }
};
// init: app.theme.recomputeColors(lui::ThemeConfig{});
```

### 10.3 Text field with caret

```cpp
lui::InputTextLayout layout;     // keep alive across frames
std::string text; size_t caret = 0; uint64_t lastKeyMs = 0; bool focused = true;

// on key: text.insert(caret, utf8); caret += utf8.size(); lastKeyMs = now;
// backspace: size_t p = lui::utf8PrevChar(text, caret); text.erase(p, caret - p); caret = p;

lui::drawTextField(cr, theme, {
  .rect = {24, 24, 320, 56}, .label = "API key", .displayText = text,
  .placeholder = "Paste here", .focused = focused, .layout = &layout,
  .caretDisplayPos = caret,
  .caretAlpha = focused ? lui::caretBlinkAlpha(now, lastKeyMs) : 0.0});
// keep redrawing (~every 50ms) while focused for blinking.
```

### 10.4 Scrollable streaming Markdown

```cpp
lui::MarkdownDoc doc; lui::SpringValue scroll{0};
double viewTop = 60, viewH = 400, width = 520;

doc.update(streamedText, width, theme);
double maxScroll = std::max(0.0, doc.totalHeight() - viewH);
// on wheel: scroll.animateTo(std::clamp(scroll.target() + dy, 0.0, maxScroll), lui::SpringSpec::PixelDefault(), now);

cairo_save(cr);
cairo_rectangle(cr, 0, viewTop, width + 40, viewH); cairo_clip(cr);
double y = viewTop - scroll.value();
doc.draw(cr, 20, y, viewTop, viewTop + viewH, theme);
cairo_restore(cr);
lui::drawVerticalFadeEdge(cr, 0, viewTop, width + 40, 16, theme.colors.colLayer0, true);
lui::drawScrollbar(cr, width + 30, viewTop, viewH, scroll.value(), maxScroll, viewH,
                   theme.colors.colOnLayer0.withAlpha(0.35));
```

---

## 11. Gotchas checklist

1. Call `theme.recomputeColors(...)` before drawing — otherwise `theme.colors` is all transparent.
2. Install **Material Symbols Rounded**, otherwise icons render as words.
3. `Color::mix(a, b, pct)` — `pct` is the weight of **`a`**.
4. IDs in `ControlAnimSet` must be non-zero; 0 means "none".
5. Keep requesting frames while any `update()/tick()` returned true or `running()` is true;
   also while a loading indicator, aura, or blinking caret is visible.
6. `InputTextLayout`, `MarkdownDoc` are move-only and own Pango objects — keep them alive
   across frames (don't recreate per frame).
7. All string offsets are **UTF-8 byte offsets**; use `utf8*` helpers, never `±1`.
8. Escape user text with `escapePangoMarkup` before putting it into markup functions.
9. HiDPI: `cairo_scale(cr, s, s)` once on your buffer; pass logical coordinates everywhere.
10. Single-threaded: Pango/Cairo caches are global and not locked.
11. ABI: SONAME is `.so.1`; layouts of public structs (`*Props`, `Theme`) are part of the
    ABI — rebuild consumers when upgrading across minor versions to be safe.

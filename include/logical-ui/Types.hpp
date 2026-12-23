#pragma once

#include <logical-ui/Export.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <unordered_map>

namespace lui {

struct Vec2 {
  double x = 0.0;
  double y = 0.0;
};

struct Rect {
  double x = 0.0;
  double y = 0.0;
  double w = 0.0;
  double h = 0.0;

  bool contains(double px, double py) const {
    return px >= x && px <= (x + w) && py >= y && py <= (y + h);
  }
};

struct Color {
  double r = 0.0;
  double g = 0.0;
  double b = 0.0;
  double a = 1.0;

  static Color fromHex(const std::string &hex, double alpha = 1.0) {
    size_t off0 = (!hex.empty() && hex[0] == '#') ? 1 : 0;
    size_t len = hex.size() - off0;
    auto hexByte = [&](size_t off) -> double {
      if (off + 2 > hex.size())
        return 0.0;
      unsigned int v = 0;
      for (int i = 0; i < 2; ++i) {
        char c = hex[off + i];
        v <<= 4;
        if (c >= '0' && c <= '9')
          v |= static_cast<unsigned int>(c - '0');
        else if (c >= 'a' && c <= 'f')
          v |= static_cast<unsigned int>(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
          v |= static_cast<unsigned int>(c - 'A' + 10);
      }
      return v / 255.0;
    };
    if (len == 6) {
      return {hexByte(off0), hexByte(off0 + 2), hexByte(off0 + 4), alpha};
    } else if (len == 8) {
      return {hexByte(off0 + 2), hexByte(off0 + 4), hexByte(off0 + 6),
              hexByte(off0) * alpha};
    }
    return {0, 0, 0, alpha};
  }

  static double clamp01(double v) { return std::min(1.0, std::max(0.0, v)); }

  // Returns pct * c1 + (1.0 - pct) * c2.
  static Color mix(const Color &c1, const Color &c2, double pct = 0.5) {
    return {
        pct * c1.r + (1.0 - pct) * c2.r,
        pct * c1.g + (1.0 - pct) * c2.g,
        pct * c1.b + (1.0 - pct) * c2.b,
        pct * c1.a + (1.0 - pct) * c2.a,
    };
  }

  static Color transparentize(const Color &c, double percentage = 1.0) {
    return {c.r, c.g, c.b, c.a * clamp01(1.0 - percentage)};
  }

  static Color solveOverlayColor(const Color &baseColor,
                                 const Color &targetColor,
                                 double overlayOpacity) {
    if (overlayOpacity <= 0.0001)
      return {targetColor.r, targetColor.g, targetColor.b, 0.0};
    double invA = 1.0 - overlayOpacity;
    double rr = (targetColor.r - baseColor.r * invA) / overlayOpacity;
    double gg = (targetColor.g - baseColor.g * invA) / overlayOpacity;
    double bb = (targetColor.b - baseColor.b * invA) / overlayOpacity;
    return {clamp01(rr), clamp01(gg), clamp01(bb), overlayOpacity};
  }

  double hslLightness() const {
    double mx = std::max({r, g, b});
    double mn = std::min({r, g, b});
    return (mx + mn) * 0.5;
  }

  Color withAlpha(double newAlpha) const { return {r, g, b, newAlpha}; }
};

enum class EasingType {
  Linear,
  OutCubic,
  InCubic,
  OutQuad,
  InQuad,
  InOutQuad,
  InOutSine,
  ExpressiveEffects,
  EmphasizedDecel
};

inline double evalCubicBezier(double t, double x1, double y1, double x2,
                              double y2) {
  if (t <= 0.0)
    return 0.0;
  if (t >= 1.0)
    return 1.0;
  auto sampleX = [&](double u) {
    double inv = 1.0 - u;
    return 3.0 * inv * inv * u * x1 + 3.0 * inv * u * u * x2 + u * u * u;
  };
  auto sampleDX = [&](double u) {
    double inv = 1.0 - u;
    return 3.0 * inv * inv * x1 + 6.0 * inv * u * (x2 - x1) +
           3.0 * u * u * (1.0 - x2);
  };
  auto sampleY = [&](double u) {
    double inv = 1.0 - u;
    return 3.0 * inv * inv * u * y1 + 3.0 * inv * u * u * y2 + u * u * u;
  };

  double u = t;
  for (int i = 0; i < 8; ++i) {
    double err = sampleX(u) - t;
    if (std::abs(err) < 1e-5)
      break;
    double d = sampleDX(u);
    if (std::abs(d) < 1e-6)
      break;
    u = std::min(1.0, std::max(0.0, u - err / d));
  }
  return sampleY(u);
}

inline double evalEasing(EasingType type, double t) {
  t = std::min(1.0, std::max(0.0, t));
  switch (type) {
  case EasingType::Linear:
    return t;
  case EasingType::OutCubic: {
    double u = 1.0 - t;
    return 1.0 - u * u * u;
  }
  case EasingType::InCubic:
    return t * t * t;
  case EasingType::OutQuad: {
    double u = 1.0 - t;
    return 1.0 - u * u;
  }
  case EasingType::InQuad:
    return t * t;
  case EasingType::InOutQuad: {
    double u = -2.0 * t + 2.0;
    return t < 0.5 ? 2.0 * t * t : 1.0 - (u * u) * 0.5;
  }
  case EasingType::InOutSine:
    return -(std::cos(3.14159265358979323846 * t) - 1.0) * 0.5;
  case EasingType::ExpressiveEffects:
    return evalCubicBezier(t, 0.34, 0.80, 0.34, 1.00);
  case EasingType::EmphasizedDecel:
    return evalCubicBezier(t, 0.05, 0.70, 0.10, 1.00);
  }
  return t;
}

class AnimValue {
public:
  AnimValue() = default;
  explicit AnimValue(double initial)
      : value_(initial), start_(initial), target_(initial) {}

  void setImmediate(double v) {
    value_ = start_ = target_ = v;
    running_ = false;
  }

  void animateTo(double target, double durationMs, EasingType easing,
                 uint64_t nowMs, double delayMs = 0.0) {
    if (std::abs(target - target_) < 1e-4 &&
        (running_ || std::abs(value_ - target) < 1e-4)) {
      return;
    }
    start_ = value_;
    target_ = target;
    durationMs_ = std::max(1.0, durationMs);
    easing_ = easing;
    startMs_ = nowMs + static_cast<uint64_t>(std::max(0.0, delayMs));
    running_ = true;
    if (std::abs(target_ - start_) < 1e-4 && delayMs <= 0.0) {
      value_ = target_;
      running_ = false;
    }
  }

  void animateFromTo(double from, double to, double durationMs,
                     EasingType easing, uint64_t nowMs, double delayMs = 0.0) {
    value_ = start_ = from;
    target_ = to;
    durationMs_ = std::max(1.0, durationMs);
    easing_ = easing;
    startMs_ = nowMs + static_cast<uint64_t>(std::max(0.0, delayMs));
    running_ = true;
  }

  bool update(uint64_t nowMs) {
    if (!running_)
      return false;
    if (nowMs < startMs_)
      return true;
    double elapsed = static_cast<double>(nowMs - startMs_);
    double t = elapsed / durationMs_;
    if (t >= 1.0) {
      bool changed = std::abs(value_ - target_) > 1e-6;
      value_ = target_;
      running_ = false;
      return changed;
    }
    double k = evalEasing(easing_, t);
    value_ = start_ + (target_ - start_) * k;
    return true;
  }

  double value() const { return value_; }
  double target() const { return target_; }
  bool running() const { return running_; }

private:
  double value_ = 0.0;
  double start_ = 0.0;
  double target_ = 0.0;
  double durationMs_ = 160.0;
  uint64_t startMs_ = 0;
  EasingType easing_ = EasingType::OutCubic;
  bool running_ = false;
};

// Material 3 Expressive damped harmonic spring specifications
struct SpringSpec {
  double stiffness = 380.0;
  double dampingRatio = 0.80;
  double posEps = 0.001;
  double velEps = 0.005;

  static constexpr SpringSpec SpatialFast() {
    return {800.0, 0.60, 0.001, 0.005};
  }
  static constexpr SpringSpec SpatialDefault() {
    return {380.0, 0.80, 0.001, 0.005};
  }
  static constexpr SpringSpec SpatialSlow() {
    return {200.0, 0.80, 0.001, 0.005};
  }
  static constexpr SpringSpec EffectsFast() {
    return {3800.0, 1.00, 0.001, 0.005};
  }
  static constexpr SpringSpec EffectsDefault() {
    return {1600.0, 1.00, 0.001, 0.005};
  }
  static constexpr SpringSpec EffectsSlow() {
    return {800.0, 1.00, 0.001, 0.005};
  }
  static constexpr SpringSpec DismissFast() {
    return {1100.0, 1.00, 0.002, 0.01};
  }
  static constexpr SpringSpec PixelFast() {
    return {520.0, 0.84, 0.15, 1.5};
  }
  static constexpr SpringSpec PixelDefault() {
    return {380.0, 0.84, 0.15, 1.5};
  }
  static constexpr SpringSpec PixelSmooth() {
    return {260.0, 1.00, 0.15, 1.5};
  }
  static constexpr SpringSpec CaretGlide() {
    return {18000.0, 1.00, 0.25, 2.5};
  }
  static constexpr SpringSpec SheetEnter() {
    return {500.0, 0.80, 0.002, 0.025};
  }
  static constexpr SpringSpec SheetEnterResponse() {
    return {420.0, 0.82, 0.002, 0.03};
  }
  static constexpr SpringSpec SheetExit() {
    return {780.0, 1.00, 0.002, 0.025};
  }
  static constexpr SpringSpec SheetExitResponse() {
    return {1250.0, 1.00, 0.002, 0.025};
  }
};

// Exact analytical closed-form damped harmonic oscillator for M3E motion.
class SpringValue {
public:
  SpringValue() = default;
  explicit SpringValue(double initial) : value_(initial), target_(initial) {}

  void setImmediate(double v) {
    value_ = target_ = v;
    velocity_ = 0.0;
    running_ = false;
  }

  void animateTo(double target, SpringSpec spec, uint64_t nowMs) {
    if (running_ && nowMs > lastMs_) {
      update(nowMs);
    }
    if (std::abs(target - target_) <= spec.posEps * 0.25 &&
        std::abs(spec.stiffness - spec_.stiffness) < 1e-6 &&
        std::abs(spec.dampingRatio - spec_.dampingRatio) < 1e-6) {
      if (running_ || (std::abs(value_ - target) <= spec.posEps &&
                       std::abs(velocity_) <= spec.velEps)) {
        return;
      }
    }
    target_ = target;
    spec_ = spec;
    if (std::abs(value_ - target_) <= spec_.posEps &&
        std::abs(velocity_) <= spec_.velEps) {
      value_ = target_;
      velocity_ = 0.0;
      running_ = false;
      return;
    }
    if (!running_) {
      lastMs_ = nowMs;
      running_ = true;
    }
  }

  void animateFromTo(double from, double to, SpringSpec spec, uint64_t nowMs,
                     double initialVel = 0.0) {
    value_ = from;
    target_ = to;
    velocity_ = initialVel;
    spec_ = spec;
    lastMs_ = nowMs;
    if (std::abs(value_ - target_) <= spec_.posEps &&
        std::abs(velocity_) <= spec_.velEps) {
      value_ = target_;
      velocity_ = 0.0;
      running_ = false;
    } else {
      running_ = true;
    }
  }

  void impulse(double deltaVel, uint64_t nowMs) {
    if (running_ && nowMs > lastMs_) {
      update(nowMs);
    }
    velocity_ += deltaVel;
    if (!running_) {
      lastMs_ = nowMs;
      running_ = true;
    }
  }

  void stepDeltaSec(double dtSec) {
    if (!running_ || dtSec <= 0.0)
      return;
    uint64_t savedLast = lastMs_;
    uint64_t deltaMs = static_cast<uint64_t>(std::round(dtSec * 1000.0));
    if (deltaMs > 0) {
      update(lastMs_ + deltaMs);
      lastMs_ = savedLast;
    }
  }

  bool update(uint64_t nowMs) {
    if (!running_)
      return false;
    if (nowMs <= lastMs_) {
      if (std::abs(value_ - target_) <= spec_.posEps &&
          std::abs(velocity_) <= spec_.velEps) {
        value_ = target_;
        velocity_ = 0.0;
        running_ = false;
      }
      return false;
    }
    double dt = std::min(0.05, static_cast<double>(nowMs - lastMs_) / 1000.0);
    lastMs_ = nowMs;

    double omega = std::sqrt(std::max(1e-6, spec_.stiffness));
    double zeta = std::max(0.0, spec_.dampingRatio);
    double x0 = value_ - target_;
    double v0 = velocity_;

    double x1 = 0.0;
    double v1 = 0.0;
    if (zeta < 1.0 - 1e-4) {
      double wd = omega * std::sqrt(1.0 - zeta * zeta);
      double e = std::exp(-zeta * omega * dt);
      double c = std::cos(wd * dt);
      double s = std::sin(wd * dt);
      double b = (v0 + zeta * omega * x0) / wd;
      x1 = e * (x0 * c + b * s);
      v1 = e * ((b * wd - x0 * zeta * omega) * c -
                (x0 * wd + b * zeta * omega) * s);
    } else if (zeta > 1.0 + 1e-4) {
      double g = omega * std::sqrt(zeta * zeta - 1.0);
      double r1 = -omega * zeta + g;
      double r2 = -omega * zeta - g;
      double c1 = (v0 - r2 * x0) / (2.0 * g);
      double c2 = x0 - c1;
      double e1 = std::exp(r1 * dt);
      double e2 = std::exp(r2 * dt);
      x1 = c1 * e1 + c2 * e2;
      v1 = c1 * r1 * e1 + c2 * r2 * e2;
    } else {
      double e = std::exp(-omega * dt);
      double b = v0 + omega * x0;
      x1 = e * (x0 + b * dt);
      v1 = e * (b - omega * (x0 + b * dt));
    }

    double prevVal = value_;
    value_ = target_ + x1;
    velocity_ = v1;

    if (std::abs(x1) <= spec_.posEps && std::abs(v1) <= spec_.velEps) {
      value_ = target_;
      velocity_ = 0.0;
      running_ = false;
    }
    return std::abs(value_ - prevVal) > 1e-7 || running_;
  }

  double value() const { return value_; }
  double target() const { return target_; }
  double velocity() const { return velocity_; }
  bool running() const { return running_; }

private:
  double value_ = 0.0;
  double target_ = 0.0;
  double velocity_ = 0.0;
  SpringSpec spec_ = SpringSpec::SpatialDefault();
  uint64_t lastMs_ = 0;
  bool running_ = false;
};

struct ControlAnim {
  SpringValue hover{0.0};
  SpringValue press{0.0};
};

class LUI_API ControlAnimSet {
public:
  void clear();
  void setHovered(int id, uint64_t nowMs);
  void setPressed(int id, bool pressed, uint64_t nowMs);
  void onPointerLeave(uint64_t nowMs);

  bool tick(uint64_t nowMs, bool active = true);
  bool running() const;

  double hover(int id) const;
  double press(int id) const;

  int hoveredId() const { return hoveredId_; }
  int pressedId() const { return pressedId_; }
  bool pointerDown() const { return pointerDown_; }
  void setPointerDown(bool down) { pointerDown_ = down; }
  void resetPointerState() {
    hoveredId_ = 0;
    pressedId_ = 0;
    pointerDown_ = false;
  }

  const ControlAnim *find(int id) const;
  ControlAnim &ensure(int id);

private:
  std::unordered_map<int, ControlAnim> anims_;
  int hoveredId_ = 0;
  int pressedId_ = 0;
  bool pointerDown_ = false;
};

struct RippleState {
  AnimValue radius{0.0};
  AnimValue opacity{0.0};
  double cx = 0.0;
  double cy = 0.0;

  void trigger(double localX, double localY, double maxRadius, uint64_t nowMs) {
    cx = localX;
    cy = localY;
    radius.animateFromTo(0.0, maxRadius, 340.0, EasingType::EmphasizedDecel,
                         nowMs);
    opacity.setImmediate(0.18);
  }

  void release(uint64_t nowMs) {
    if (opacity.value() > 0.004) {
      opacity.animateTo(0.0, 240.0, EasingType::OutCubic, nowMs);
    }
  }

  bool update(uint64_t nowMs) {
    bool c = false;
    c |= radius.update(nowMs);
    c |= opacity.update(nowMs);
    return c;
  }

  bool running() const { return radius.running() || opacity.running(); }
};

struct MaterialColors {
  bool darkmode = true;
  Color m3background = Color::fromHex("#121318");
  Color m3onBackground = Color::fromHex("#e3e1e9");
  Color m3surface = Color::fromHex("#121318");
  Color m3surfaceBright = Color::fromHex("#38393f");
  Color m3surfaceContainerLowest = Color::fromHex("#0d0e13");
  Color m3surfaceContainerLow = Color::fromHex("#1b1b21");
  Color m3surfaceContainer = Color::fromHex("#1f1f25");
  Color m3surfaceContainerHigh = Color::fromHex("#292a2f");
  Color m3surfaceContainerHighest = Color::fromHex("#34343a");
  Color m3onSurface = Color::fromHex("#e3e1e9");
  Color m3onSurfaceVariant = Color::fromHex("#c6c5d0");
  Color m3inverseSurface = Color::fromHex("#e3e1e9");
  Color m3inverseOnSurface = Color::fromHex("#303036");
  Color m3outline = Color::fromHex("#90909a");
  Color m3outlineVariant = Color::fromHex("#45464f");
  Color m3shadow = Color::fromHex("#000000");
  Color m3primary = Color::fromHex("#b9c3ff");
  Color m3onPrimary = Color::fromHex("#212c61");
  Color m3primaryContainer = Color::fromHex("#384379");
  Color m3onPrimaryContainer = Color::fromHex("#dde1ff");
  Color m3secondary = Color::fromHex("#c3c5dd");
  Color m3onSecondary = Color::fromHex("#2c2f42");
  Color m3secondaryContainer = Color::fromHex("#424659");
  Color m3onSecondaryContainer = Color::fromHex("#dfe1f9");
  Color m3tertiary = Color::fromHex("#e5bad8");
  Color m3onTertiary = Color::fromHex("#44263e");
  Color m3tertiaryContainer = Color::fromHex("#5c3c55");
  Color m3onTertiaryContainer = Color::fromHex("#ffd7f3");
  Color m3error = Color::fromHex("#ffb4ab");
  Color m3onError = Color::fromHex("#690005");
  Color m3errorContainer = Color::fromHex("#93000a");
  Color m3onErrorContainer = Color::fromHex("#ffdad6");
};

struct PanelColors {
  Color colSubtext;
  Color colLayer0Base;
  Color colLayer0;
  Color colOnLayer0;
  Color colLayer0Border;
  Color colLayer1Base;
  Color colLayer1;
  Color colOnLayer1;
  Color colLayer1Hover;
  Color colLayer1Active;
  Color colLayer2Base;
  Color colLayer2;
  Color colPrimary;
  Color colOnPrimary;
  Color colPrimaryHover;
  Color colPrimaryActive;
  Color colSecondaryContainer;
  Color colOnSecondaryContainer;
  Color colOnSurfaceVariant;
  Color colTooltip;
  Color colOnTooltip;
  Color colShadow;
  Color colOutlineVariant;
  Color colError;
  Color colCodeBg;
};

struct ThemeConfig {
  bool extraBackgroundTint = true;
  bool transparencyEnable = false;
  bool transparencyAutomatic = true;
  double backgroundTransparency = 0.11;
  double contentTransparency = 0.57;
  std::string fontMain = "Google Sans Flex";
};

struct Theme {
  MaterialColors m3;
  PanelColors colors;

  double roundingVerySmall = 8.0;
  double roundingSmall = 12.0;
  double roundingNormal = 18.0;
  double roundingLarge = 24.0;
  double roundingFull = 9999.0;

  double fontSmallest = 11.0;
  double fontSmaller = 12.5;
  double fontSmall = 13.5;
  double fontNormal = 14.5;
  double fontLarger = 16.5;

  std::string fontMain = "Google Sans Flex";
  std::string fontMono = "JetBrains Mono, monospace";
  std::string fontIconMaterial = "Material Symbols Rounded";

  void recomputeColors(const ThemeConfig &cfg,
                       double wallpaperVibrancy = 0.3) {
    m3.darkmode = (m3.m3background.hslLightness() < 0.5);

    double autoBgTrans =
        std::max(0.0,
                 std::min(0.22, 0.5768 * wallpaperVibrancy * wallpaperVibrancy -
                                    0.759 * wallpaperVibrancy + 0.2896)) -
        0.12 * (m3.darkmode ? 0.0 : 1.0);
    autoBgTrans = Color::clamp01(autoBgTrans);
    double autoContentTrans = 0.88;

    double bgTrans = cfg.transparencyEnable
                         ? (cfg.transparencyAutomatic
                                ? autoBgTrans
                                : cfg.backgroundTransparency)
                         : 0.0;
    double contentTrans =
        cfg.transparencyAutomatic ? autoContentTrans : cfg.contentTransparency;

    colors.colSubtext = m3.m3outline;
    colors.colLayer0Base = Color::mix(m3.m3background, m3.m3primary,
                                      cfg.extraBackgroundTint ? 0.99 : 1.0);
    colors.colLayer0 = Color::transparentize(colors.colLayer0Base, bgTrans);
    colors.colOnLayer0 = m3.m3onBackground;
    colors.colLayer0Border =
        Color::mix(m3.m3outlineVariant, colors.colLayer0Base, 0.55);

    colors.colLayer1Base = m3.m3surfaceContainerLow;
    colors.colLayer1 = Color::solveOverlayColor(
        colors.colLayer0Base, colors.colLayer1Base, 1.0 - contentTrans);
    colors.colOnLayer1 = m3.m3onSurfaceVariant;
    colors.colLayer1Hover =
        Color::mix(colors.colLayer1Base, colors.colOnLayer0, 0.90);
    colors.colLayer1Active =
        Color::mix(colors.colLayer1Base, colors.colOnLayer0, 0.82);

    colors.colLayer2Base = m3.m3surfaceContainer;
    colors.colLayer2 = m3.m3surfaceContainer;

    colors.colPrimary = m3.m3primary;
    colors.colOnPrimary = m3.m3onPrimary;
    colors.colPrimaryHover =
        Color::mix(colors.colPrimary, colors.colOnLayer0, 0.88);
    colors.colPrimaryActive =
        Color::mix(colors.colPrimary, colors.colOnLayer0, 0.76);

    colors.colSecondaryContainer = m3.m3secondaryContainer;
    colors.colOnSecondaryContainer = m3.m3onSecondaryContainer;
    colors.colOnSurfaceVariant = m3.m3onSurfaceVariant;

    colors.colTooltip = m3.m3inverseSurface;
    colors.colOnTooltip = m3.m3inverseOnSurface;
    colors.colShadow = Color::transparentize(m3.m3shadow, 0.65);
    colors.colOutlineVariant = m3.m3outlineVariant;
    colors.colError = m3.m3error;
    colors.colCodeBg =
        m3.darkmode ? m3.m3surfaceContainerHighest : m3.m3surfaceContainerHigh;

    fontMain = cfg.fontMain.empty() ? "Google Sans Flex" : cfg.fontMain;
  }
};

} // namespace lui

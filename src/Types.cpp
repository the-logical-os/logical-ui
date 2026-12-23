#include <logical-ui/Types.hpp>

#include <algorithm>
#include <cmath>

namespace lui {

void ControlAnimSet::clear() {
  anims_.clear();
  hoveredId_ = 0;
  pressedId_ = 0;
  pointerDown_ = false;
}

void ControlAnimSet::setHovered(int id, uint64_t nowMs) {
  if (id == hoveredId_)
    return;
  if (hoveredId_ != 0)
    anims_[hoveredId_].hover.animateTo(0.0, SpringSpec::EffectsFast(), nowMs);
  hoveredId_ = id;
  if (hoveredId_ != 0)
    anims_[hoveredId_].hover.animateTo(1.0, SpringSpec::EffectsFast(), nowMs);
}

void ControlAnimSet::setPressed(int id, bool pressed, uint64_t nowMs) {
  if (pressed) {
    pointerDown_ = true;
    pressedId_ = id;
    if (id != 0) {
      auto &anim = anims_[id];
      anim.hover.animateTo(1.0, SpringSpec::EffectsFast(), nowMs);
      anim.press.animateTo(1.0, SpringSpec::SpatialFast(), nowMs);
    }
  } else {
    pointerDown_ = false;
    int prev = pressedId_;
    pressedId_ = 0;
    if (prev != 0)
      anims_[prev].press.animateTo(0.0, SpringSpec::SpatialFast(), nowMs);
    if (id != 0 && id != prev)
      anims_[id].press.animateTo(0.0, SpringSpec::SpatialFast(), nowMs);
  }
}

void ControlAnimSet::onPointerLeave(uint64_t nowMs) {
  pointerDown_ = false;
  hoveredId_ = 0;
  pressedId_ = 0;
  for (auto &kv : anims_) {
    kv.second.hover.animateTo(0.0, SpringSpec::EffectsFast(), nowMs);
    kv.second.press.animateTo(0.0, SpringSpec::SpatialFast(), nowMs);
  }
}

bool ControlAnimSet::tick(uint64_t nowMs, bool active) {
  if (active) {
    if (hoveredId_ != 0)
      anims_[hoveredId_];
    if (pressedId_ != 0)
      anims_[pressedId_];
  }

  bool changed = false;
  for (auto it = anims_.begin(); it != anims_.end();) {
    bool activeHover = active && (it->first == hoveredId_);
    bool activePress =
        active && pointerDown_ && (it->first == pressedId_) && activeHover;
    it->second.hover.animateTo(activeHover ? 1.0 : 0.0,
                               SpringSpec::EffectsFast(), nowMs);
    it->second.press.animateTo(activePress ? 1.0 : 0.0,
                               SpringSpec::SpatialFast(), nowMs);
    changed |= it->second.hover.update(nowMs);
    changed |= it->second.press.update(nowMs);
    if (!activeHover && !activePress && !it->second.hover.running() &&
        !it->second.press.running() &&
        std::abs(it->second.hover.value()) <= 0.002 &&
        std::abs(it->second.press.value()) <= 0.002) {
      it = anims_.erase(it);
    } else {
      ++it;
    }
  }
  return changed;
}

bool ControlAnimSet::running() const {
  for (const auto &kv : anims_) {
    if (kv.second.hover.running() || kv.second.press.running())
      return true;
  }
  return false;
}

double ControlAnimSet::hover(int id) const {
  if (auto it = anims_.find(id); it != anims_.end())
    return Color::clamp01(it->second.hover.value());
  return 0.0;
}

double ControlAnimSet::press(int id) const {
  if (auto it = anims_.find(id); it != anims_.end())
    return std::clamp(it->second.press.value(), -0.25, 1.25);
  return 0.0;
}

const ControlAnim *ControlAnimSet::find(int id) const {
  if (auto it = anims_.find(id); it != anims_.end())
    return &it->second;
  return nullptr;
}

ControlAnim &ControlAnimSet::ensure(int id) { return anims_[id]; }

} // namespace lui

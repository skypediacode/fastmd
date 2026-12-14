#pragma once

#include <optional>

// The one set of hover-motion parameters (DESIGN.md, Motion). Every fade uses
// QEasingCurve::OutCubic with these durations.
namespace Motion {

inline constexpr int HoverInMs = 120;
inline constexpr int HoverOutMs = 170;

// Windows Settings > Accessibility > Visual effects > Animation effects. Read on
// each call, so a change applies to the next transition.
bool enabled();

// ms, or 0 when animations are off.
inline int duration(int ms) { return enabled() ? ms : 0; }

void setEnabledForTesting(std::optional<bool> enabled);

}

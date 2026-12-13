// SPDX-License-Identifier: MIT
#pragma once

// The colours bands and bodies are painted in. True-colour values are tuned
// to look like real parts; lower colour levels downgrade them (term::sgr) and
// always show the IEC code as text, so nothing depends on the paint alone.

#include "core/Colour.h"
#include "term/Colour.h"

namespace ncc::ui {

[[nodiscard]] constexpr term::Rgb bandRgb(Colour c) noexcept
{
    using term::rgb;
    switch (c) {
    case Colour::Black:  return rgb(0x1c1c1c);
    case Colour::Brown:  return rgb(0x7b3f14);
    case Colour::Red:    return rgb(0xd0262d);
    case Colour::Orange: return rgb(0xf28322);
    case Colour::Yellow: return rgb(0xf5d000);
    case Colour::Green:  return rgb(0x23944a);
    case Colour::Blue:   return rgb(0x1f5bc9);
    case Colour::Violet: return rgb(0x8a3fd1);
    case Colour::Grey:   return rgb(0x8a8a8a);
    case Colour::White:  return rgb(0xf4f4f4);
    case Colour::Gold:   return rgb(0xc9a23f);
    case Colour::Silver: return rgb(0xc4c7cc);
    case Colour::Pink:   return rgb(0xf49ac1);
    case Colour::None:   return rgb(0xd9c296); // shows the body through
    }
    return {};
}

// Carbon-film beige for 3/4-band parts, metal-film blue for 5/6-band.
[[nodiscard]] constexpr term::Rgb bodyRgb(int bandCount) noexcept
{
    return bandCount >= 5 ? term::rgb(0x7fb2e5) : term::rgb(0xd9c296);
}

inline constexpr term::Rgb kLeadRgb = term::rgb(0x9a9a9a);

} // namespace ncc::ui

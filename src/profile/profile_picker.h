// nacho-recomp: "Who's playing?", the profile picker shown before the game
// starts. Pick a profile, make a new one or delete one, with the controller,
// the keyboard or the mouse.

#pragma once

#include <cstdint>
#include <functional>
#include <optional>

#include "profile_store.h"

namespace rex::hid {
class IInputSystem;
}
namespace rex::ui {
class IUISystem;
}

namespace dcc {

// Shows the picker and runs |run_frame| (App::RunFrame) until a profile is
// picked; returns it, or nothing when the app is closing. With the
// environment variable DCC_PROFILE naming a profile, picks it at once.
std::optional<Profile> PickProfile(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input,
                                   uint32_t user_language,
                                   const std::function<bool()>& run_frame);

}  // namespace dcc

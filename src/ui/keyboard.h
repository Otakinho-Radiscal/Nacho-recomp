// nacho-recomp: the keyboard as player 1's controller.
//
// The SDK's keyboard pad (hid.mnk_mode) turns keys into the controller's
// buttons and sticks, one hid.keybind_* setting per button. The port turns it
// on with keys for a platformer (WASD or the arrows move, Space jumps, Shift
// runs, Esc pauses), and the guide's Controls blade changes them one by one.
// Patch 0003 of the SDK lets Shift, Ctrl and Alt be keys on their own and
// keeps a held one from blocking the others (running while jumping).

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace dcc::keyboard {

struct Binding {
  const char* setting;  // hid.keybind_*
  const char* keys;     // the port's keys, as the setting reads them
};

// Every binding the port gives keys to, in the SDK's names.
const std::vector<Binding>& Bindings();

// The keyboard as a controller, with the port's keys, at the title layer:
// dcc.toml, the environment and the command line still change them. Call
// from the app's OnConfigure.
void UseDefaults();

// The keys of a binding (hid.keybind_*) as a person reads them: "Space, Enter".
std::string Shown(std::string_view keys, bool portuguese);

// Gives a binding a single key (or mouse button), takes that key from the
// others so one key is one button, and saves dcc.toml. False when the setting
// refused it (the command line holds it).
bool Assign(const char* setting, std::string_view key);

// Every binding back to the port's keys, saved.
void ResetAll();

// --- On the UI thread, inside an ImGui frame ---------------------------------

// The key or mouse button pressed this frame, as a binding names it ("Space",
// "Shift", "LMB"), or empty. Esc, F1 (the guide) and F6 (the avatar editor)
// are left to the caller.
std::string Pressed();

// True while a key is held and for a moment after. With the keyboard as a
// controller a key also shows as the pad's button, so the port's screens,
// which take keys as keys, leave the pad alone meanwhile.
bool InUse();

}  // namespace dcc::keyboard

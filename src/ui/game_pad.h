// nacho-recomp: player 1's controller for the port's own screens (the
// avatar editor and the guide).
//
// The pad is read where the game reads it (XInputGetState): the screens take
// a snapshot from there, the shortcuts that open them are seen there, and the
// game is handed idle pads while a screen is up and never sees the Guide
// button. Should the game stop reading while a screen is up, a thread of the
// port's reads the pad instead.

#pragma once

#include <cstdint>
#include <functional>

namespace rex::hid {
class IInputSystem;
}

namespace dcc::pad {

// Starts the thread that reads player 1's controller when the game doesn't;
// call once the game is launched (not before: the profile picker reads the
// pad from the UI thread). Stop before the input system goes.
void Start(rex::hid::IInputSystem& input);
void Stop();

struct State {
  uint16_t buttons = 0;  // XINPUT_GAMEPAD buttons, the Guide button (0x0400) included
  uint8_t left_trigger = 0, right_trigger = 0;
  int16_t thumb_lx = 0, thumb_ly = 0;
};

// Player 1's controller as last read. Calling the input system from the UI
// thread can deadlock with a guest thread that holds it while the SDL driver
// waits for the UI thread, so the screens read it from here.
State Read();

// The screens that take the controller from the game.
enum class Screen { kAvatarEditor, kGuide, kCount };

// Called by a screen for every frame it draws. While a screen drew a frame
// in the last 0.3 s the game reads idle pads and no keystrokes, so a screen
// that is gone never leaves the controllers dead.
void MarkDrawn(Screen screen);
bool OnScreen(Screen screen);
bool AnyOnScreen();

// Calls |fn| when all of |buttons| go down together on player 1's
// controller, on the thread that read the pad (post to the UI thread from
// there).
void OnPress(uint16_t buttons, std::function<void()> fn);

}  // namespace dcc::pad

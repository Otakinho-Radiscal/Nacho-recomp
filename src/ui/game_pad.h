// nacho-recomp: player 1's controller for the port's own screens (the
// avatar editor and the guide).
//
// The pad is read where the game reads it (XInputGetState), which it keeps
// doing while the guide is up: the screens take a snapshot from there, the
// shortcuts that open them are seen there, and the game is handed idle pads
// while a screen is up and never sees the Guide button. The port doesn't read
// the input system itself: a read waits for the UI thread (the SDL driver
// pumps its events there), so a read of the port's own deadlocked with the
// profile picker, which reads from the UI thread, and with the shutdown.

#pragma once

#include <cstdint>
#include <functional>

namespace rex::hid {
class IInputSystem;
}

namespace dcc::pad {

struct State {
  uint16_t buttons = 0;  // XINPUT_GAMEPAD buttons, the Guide button (0x0400) included
  uint8_t left_trigger = 0, right_trigger = 0;
  int16_t thumb_lx = 0, thumb_ly = 0;
};

// Player 1's controller as the game last read it.
State Read();

// Every player's controller at once, for a screen that any player may use
// (signing in to local multiplayer): the buttons of all, the stick that is
// pushed furthest.
State ReadAny();

// Whether the game got a pad for player |user| (0 to 3) in the last second.
bool Connected(uint32_t user);

// Of the players in |users| (a bit per player), the one who pressed A or
// Start last, in the last |within| seconds; -1 for none.
int LastJoinPress(uint32_t users, double within);

// The battery of player 1's controller, for the guide: shown only while the
// controller runs on its battery (not on a cable), in quarters when known.
struct Battery {
  bool shown = false;
  int bars = -1;  // 0 to 4, -1 when the level isn't known
};
Battery ReadBattery();

// The input system the battery comes from; call from the app's OnInit. It is
// asked from the game's own pad reads, never from the UI thread.
void SetInput(rex::hid::IInputSystem* input);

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

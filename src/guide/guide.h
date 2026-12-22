// nacho-recomp: the guide, the port's menu, in the style of the Xbox 360's
// guide (the 2008 dashboard's): a panel over the game with blades to flip
// through with LB and RB.
//
// The Guide button (or F1) opens it. Its blades:
//   About         the port, the game's version, what was found
//   Achievements  the game's achievements and avatar awards
//   <gamertag>    resume, achievements, avatar editor, quit
//   Players       who plays as players 2 to 4 in local multiplayer
//   Video         full screen, vertical sync, aspect ratio, resolution scale
//   Settings      volume, vibration, the guide's sounds
// While it is open the game reads idle controllers and is told the system
// UI is up (XN_SYS_UI), as a console tells it. Achievements unlocked pop up
// at the bottom of the screen in the same style. The console's own sounds
// play when tools/prepare_sounds.py has taken them out of the player's
// system update (see guide_sounds.h).

#pragma once

#include <cstdint>
#include <functional>

namespace rex::apu {
class IAudioSystem;
}
namespace rex::kernel {
class TitleRuntime;
}
namespace rex::ui {
class IUISystem;
}

namespace dcc::guide {

// Adds the guide and its settings; call from the app's OnInit. |quit| closes
// the game.
void Register(rex::ui::IUISystem& ui, std::function<void()> quit);

// Once the title is loaded: its achievements, the pop-ups and the sounds.
void Attach(rex::kernel::TitleRuntime& title, rex::apu::IAudioSystem& audio);

// Before the game is unloaded (it exited, or is started again): lets go of
// its achievements.
void Release();

// Before the app stops the game for good: Release, and the sounds stop.
void Detach();

// Opens the guide, on the achievements when |achievements|. Any thread.
// False when it can't open now (no game running).
bool Open(bool achievements);

// Opens the guide on its Players blade, to sign in who plays as player |user|
// (1 to 3) in local multiplayer. With |from_game| (the game asked for its
// sign-in screen) it closes once the player is in. Any thread. False when it
// can't open now.
bool OpenSignIn(uint32_t user, bool from_game);

}  // namespace dcc::guide

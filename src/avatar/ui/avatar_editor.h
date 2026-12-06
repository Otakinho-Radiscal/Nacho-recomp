// nacho-recomp: the in-game avatar editor.
//
// An overlay (F6, or Back + Y on the controller) with the flow of the Xbox
// 360 avatar editor: features, style, colours, body size, a new avatar,
// saved outfits, and the avatar in 3D trying on what is focused. It edits
// player 1's avatar and saves it to avatar/manifest.bin. While it is open
// the game reads its controllers as idle.

#pragma once

namespace rex::hid {
class IInputSystem;
}
namespace rex::kernel {
class TitleRuntime;
}
namespace rex::ui {
class IUISystem;
}

namespace dcc {

// Adds the editor overlay; call from the app's OnInit.
void RegisterAvatarEditor(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input,
                          rex::kernel::TitleRuntime& title);

// Whether the editor is on screen (and the game's input is held back).
bool AvatarEditorVisible();

// Draws the active profile's avatar for the profile picker, in the
// background, when its picture is missing or older than its avatar. Call
// once the game is running (it builds the avatar in guest memory).
void RefreshProfilePictureSoon();

}  // namespace dcc

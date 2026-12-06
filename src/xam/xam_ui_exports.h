// nacho-recomp: the Xbox 360 system screens the game asks XAM to open, shown
// with the ReXGlue overlays.

#pragma once

namespace rex::ui {
class IUISystem;
}

namespace dcc {

// Where the screens open; call from the app's OnInit.
void SetXamUISystem(rex::ui::IUISystem& ui);

}  // namespace dcc

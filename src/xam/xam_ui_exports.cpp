// nacho-recomp: the Xbox 360 system screens the game asks XAM to open, shown
// with the ReXGlue overlays (see xam_ui_exports.h).

#include "xam_ui_exports.h"

#include <atomic>

#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>
#include <rex/ui/ui_system.h>

namespace {

std::atomic<rex::ui::IUISystem*> ui_system{nullptr};

constexpr u32 kErrorSuccess = 0;
constexpr u32 kErrorFunctionFailed = 0x0000065B;  // ERROR_FUNCTION_FAILED

// The main menu's "Achievements" button: the SDK's achievements overlay (F7).
u32 XamShowAchievementsUI(u32 user_index) {
  rex::ui::IUISystem* ui = ui_system.load();
  if (!ui) {
    return kErrorFunctionFailed;
  }
  REXLOG_INFO("XamShowAchievementsUI(user {}): opening the achievements overlay", user_index);
  ui->PostTask([ui] { ui->ShowOverlay("achievements", true); });
  return kErrorSuccess;
}

}  // namespace

namespace dcc {

void SetXamUISystem(rex::ui::IUISystem& ui) {
  ui_system.store(&ui);
}

}  // namespace dcc

REX_EXPORT(__imp__XamShowAchievementsUI, XamShowAchievementsUI)

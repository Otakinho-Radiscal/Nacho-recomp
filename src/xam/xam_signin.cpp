// nacho-recomp: the console's sign-in screen, for a player who joins local
// multiplayer (see profile/local_players.h).
//
// The game asks for it (XShowSigninUI, one pane) when a controller with
// nobody signed in wants to play. The guide opens on its Players blade for
// that controller's player: a profile under profiles/ that nobody plays with,
// or a new one. The game hears of the new player (XN_SYS_SIGNINCHANGED) and
// that the system UI went away (XN_SYS_UI) as on a console.

#include <rex/kernel/object/notification_broadcaster.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>
#include <rex/xam/local_users.h>

#include "../guide/guide.h"
#include "../profile/local_players.h"

namespace {

constexpr u32 kErrorSuccess = 0;
constexpr u32 kOnlineEnabledOnly = 0x00000002;  // XSSUI_FLAGS_SHOWONLYONLINEENABLED

// What ReXGlue answers when there is nobody to sign in: the sign-ins as they
// are (XN_SYS_SIGNINCHANGED), and no system UI (XN_SYS_UI).
void NobodyNew() {
  if (auto* runtime = REX_RUNTIME()) {
    uint32_t mask = 1;
    for (uint32_t user = 1; user < dcc::players::kPlayers; ++user) {
      if (rex::xam::GetLocalUser(user)) {
        mask |= 1u << user;
      }
    }
    runtime->GetNotificationBroadcaster().BroadcastNotification(0x0000000A, mask);
    runtime->GetNotificationBroadcaster().BroadcastNotification(0x00000009, 0);
  }
}

u32 XamShowSigninUI(u32 panes, u32 flags) {
  // Signing in to Xbox LIVE has no screen here; a local player does.
  const int user = (flags & kOnlineEnabledOnly) ? -1 : dcc::players::JoiningPlayer();
  if (user < 0) {
    REXLOG_INFO("XamShowSigninUI(panes {}, flags {:#x}): no controller without a player",
                panes, flags);
    NobodyNew();
    return kErrorSuccess;
  }
  if (!dcc::guide::OpenSignIn(uint32_t(user), true)) {
    REXLOG_WARN("XamShowSigninUI(panes {}, flags {:#x}): the guide can't open for player {}",
                panes, flags, user + 1);
    NobodyNew();
    return kErrorSuccess;
  }
  REXLOG_INFO("XamShowSigninUI(panes {}, flags {:#x}): signing in player {} in the guide", panes,
              flags, user + 1);
  return kErrorSuccess;
}

}  // namespace

REX_EXPORT(__imp__XamShowSigninUI, XamShowSigninUI)

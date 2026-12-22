// nacho-recomp: players 2 to 4 of local multiplayer (see local_players.h).

#include "local_players.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>

#include <rex/kernel/object/notification_broadcaster.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/xam/local_users.h>

#include "../ui/game_pad.h"

namespace dcc::players {
namespace {

std::mutex mutex;
rex::kernel::TitleRuntime* title = nullptr;
std::array<std::optional<Profile>, kPlayers> signed_in;  // [0] is player 1's, from the picker
std::array<std::atomic<uint32_t>, kPlayers> revisions{};

// XN_SYS_SIGNINCHANGED, as a console sends it: with the bits of the players signed in now. The
// game reads each player's sign-in again and sets up the one who came or went.
void TellGame() {
  std::lock_guard lock(mutex);
  if (!title) {
    return;
  }
  uint32_t mask = 1;  // player 1 is always signed in
  for (uint32_t user = 1; user < kPlayers; ++user) {
    if (signed_in[user]) {
      mask |= 1u << user;
    }
  }
  title->GetNotificationBroadcaster().BroadcastNotification(0x0000000A, mask);
}

bool SameProfile(const Profile& a, const Profile& b) {
  return a.xuid == b.xuid || a.gamertag == b.gamertag;
}

}  // namespace

void Attach(rex::kernel::TitleRuntime& runtime) {
  std::lock_guard lock(mutex);
  title = &runtime;
  for (uint32_t user = 1; user < kPlayers; ++user) {
    signed_in[user].reset();
    ++revisions[user];
  }
}

void Detach() {
  std::lock_guard lock(mutex);
  title = nullptr;
}

std::optional<Profile> ProfileOf(uint32_t user) {
  if (user == 0) {
    if (const Profile* active = ActiveProfile()) {
      return *active;
    }
    return std::nullopt;
  }
  std::lock_guard lock(mutex);
  return user < kPlayers ? signed_in[user] : std::nullopt;
}

std::vector<Profile> Available() {
  std::vector<Profile> out;
  for (Profile& profile : ListProfiles()) {
    bool taken = false;
    for (uint32_t user = 0; user < kPlayers; ++user) {
      const std::optional<Profile> playing = ProfileOf(user);
      taken = taken || (playing && SameProfile(*playing, profile));
    }
    if (!taken) {
      out.push_back(std::move(profile));
    }
  }
  return out;
}

std::optional<Profile> NewPlayerProfile(uint32_t user, bool portuguese, std::string* error) {
  const std::string name = (portuguese ? "Jogador " : "Player ") + std::to_string(user + 1);
  for (Profile& profile : ListProfiles()) {
    if (profile.gamertag == name) {
      return profile;
    }
  }
  return CreateProfile(name, nullptr, error);
}

bool SignIn(uint32_t user, const Profile& profile) {
  if (user == 0 || user >= kPlayers) {
    return false;
  }
  if (!rex::xam::SignInLocalUser(user, profile.xuid, profile.gamertag)) {
    REXLOG_WARN("Players: player {} can't sign in as '{}' ({})", user + 1, profile.gamertag,
                FormatXuid(profile.xuid));
    return false;
  }
  {
    std::lock_guard lock(mutex);
    signed_in[user] = profile;
    ++revisions[user];
  }
  REXLOG_INFO("Players: player {} is '{}' ({})", user + 1, profile.gamertag,
              FormatXuid(profile.xuid));
  TellGame();
  return true;
}

bool SignOut(uint32_t user) {
  if (user == 0 || user >= kPlayers) {
    return false;
  }
  const bool was = rex::xam::SignOutLocalUser(user);
  {
    std::lock_guard lock(mutex);
    signed_in[user].reset();
    ++revisions[user];
  }
  REXLOG_INFO("Players: player {} signed out", user + 1);
  TellGame();
  return was;
}

std::filesystem::path ManifestPath(uint32_t user) {
  const std::optional<Profile> profile = ProfileOf(user);
  if (!profile) {
    return {};
  }
  std::error_code ec;
  const std::filesystem::path path = profile->dir / "manifest.bin";
  return std::filesystem::is_regular_file(path, ec) ? path : std::filesystem::path();
}

uint32_t Revision(uint32_t user) {
  return user < kPlayers ? revisions[user].load() : 0;
}

int JoiningPlayer() {
  uint32_t candidates = 0;
  for (uint32_t user = 1; user < kPlayers; ++user) {
    if (dcc::pad::Connected(user) && !rex::xam::GetLocalUser(user)) {
      candidates |= 1u << user;
    }
  }
  if (!candidates) {
    return -1;
  }
  const int pressed = dcc::pad::LastJoinPress(candidates, 10.0);
  if (pressed >= 0) {
    return pressed;
  }
  for (uint32_t user = 1; user < kPlayers; ++user) {
    if (candidates >> user & 1) {
      return int(user);
    }
  }
  return -1;
}

}  // namespace dcc::players

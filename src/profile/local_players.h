// nacho-recomp: players 2 to 4 of local multiplayer (split screen).
//
// The game has local multiplayer for 4 players. A player who joins is signed
// in with a profile of their own, as a console's sign-in screen did: the game
// asks for that screen (XamShowSigninUI), the guide shows it as its Players
// blade, and the player picks one of the profiles under profiles/ that nobody
// plays with, or a new one. ReXGlue (patch 0006) then answers for that player
// as for player 1: their gamertag, XUID and profile settings, and their saves
// apart, under their XUID. Their avatar is their profile's; the achievements
// stay player 1's.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "profile_store.h"

namespace rex::kernel {
class TitleRuntime;
}

namespace dcc::players {

constexpr uint32_t kPlayers = 4;

// Once the title is loaded; Detach before it goes. The sign-ins go with it.
void Attach(rex::kernel::TitleRuntime& title);
void Detach();

// The profile playing as player |user| (0 to 3), if any.
std::optional<Profile> ProfileOf(uint32_t user);

// The profiles nobody plays with yet, sorted by gamertag.
std::vector<Profile> Available();

// The name of the profile a new player |user| gets ("Player 2", or "Jogador 2"
// in Portuguese), made when it doesn't exist yet.
std::optional<Profile> NewPlayerProfile(uint32_t user, bool portuguese, std::string* error);

// Signs in player |user| (1 to 3) with |profile|, and tells the game
// (XN_SYS_SIGNINCHANGED). False when ReXGlue refused it.
bool SignIn(uint32_t user, const Profile& profile);

// Signs out player |user| (1 to 3), and tells the game.
bool SignOut(uint32_t user);

// The avatar of player |user| (1 to 3): their profile's manifest.bin, empty
// when nobody is signed in there or the profile has no avatar.
std::filesystem::path ManifestPath(uint32_t user);

// Goes up each time player |user| signs in or out, so the avatar a player had
// is loaded again.
uint32_t Revision(uint32_t user);

// Called when the game asks for the sign-in screen (XamShowSigninUI): the
// player who joins is the one who pressed A or Start last of those with a
// controller and nobody signed in. -1 when there is none.
int JoiningPlayer();

}  // namespace dcc::players

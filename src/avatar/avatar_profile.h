// nacho-recomp: the avatar of each local player, as the XamAvatar* exports
// hand it to the game and the avatar editor changes it.
//
// Player 1's avatar is the manifest.bin of the profile picked at start
// (profiles/<gamertag>/), or avatar/manifest.bin when no profile is in use;
// the other players get a random one for the session. The asset pack is
// avatar/AvatarAssetPack.toc (tools/prepare_avatar.py), found in
// DCC_AVATAR_DIR, ./avatar or next to the game's folder.

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace dcc {

// The AvatarAssetPack.toc the avatars are built from.
std::filesystem::path AvatarPackPath();

// The folder the avatar files are read from and saved to.
std::filesystem::path AvatarDir();

// Copies the 1000-byte manifest of |user| (0 to 3) into |out|. False when
// there is none and no random one could be made (no AvatarAssetPack).
bool GetUserManifest(uint32_t user, uint8_t* out);

// Makes |manifest| the avatar of |user|. Player 1's is written to its
// manifest.bin too; the first save keeps the file it replaces as
// manifest.orig.bin. The game is told (XN_SYS_AVATARCHANGED) and asks again. False, with a reason in |error|, when it couldn't be
// written.
bool SaveUserManifest(uint32_t user, const uint8_t* manifest,
                      std::string* error);

// Counts the saves of |user|'s avatar since the game started.
uint32_t UserManifestRevision(uint32_t user);

}  // namespace dcc

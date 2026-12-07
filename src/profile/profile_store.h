// nacho-recomp: the local profiles, each with its gamertag, XUID and avatar.
//
// A profile is a folder under profiles/ (next to the avatar folder):
//
//   profiles/<gamertag>/profile.toml   gamertag = "..."  xuid = "E000..."
//   profiles/<gamertag>/manifest.bin   the avatar (1000 bytes)
//   profiles/<gamertag>/avatar.thumb   a picture of the avatar for the picker
//   profiles/<gamertag>/outfits/       the outfits saved in the avatar editor
//
// The profile picked when the game starts signs in as player 1: the game sees
// its gamertag and XUID, its saves are kept apart (ReXGlue keeps them per
// XUID), and so are its achievements.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace dcc {

struct Profile {
  std::string gamertag;
  uint64_t xuid = 0;
  std::filesystem::path dir;
};

// A picture of an avatar: RGBA with straight alpha.
struct ProfilePicture {
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;
};

std::filesystem::path ProfilesDir();

// The profiles, sorted by gamertag.
std::vector<Profile> ListProfiles();

// Makes a profile with a new offline XUID. Its avatar is |manifest| when
// given (1000 bytes), else a random one. Gamertags are 1 to 15 letters,
// digits and spaces, starting with a letter, and unique.
std::optional<Profile> CreateProfile(const std::string& gamertag, const uint8_t* manifest,
                                     std::string* error);

// Deletes the profile's folder (its avatar, picture and outfits). Its saves
// and achievements stay under the ReXGlue user folder.
bool DeleteProfile(const Profile& profile, std::string* error);

// Whether |gamertag| can name a new profile; the reason when it can't.
bool ValidGamertag(const std::string& gamertag, std::string* error);

// The profile signed in as player 1, if one was picked.
void SetActiveProfile(const Profile& profile);
const Profile* ActiveProfile();

// The gamertag of the profile picked last, to focus it next time.
std::string LastProfile();

// The avatar of player 1: the active profile's manifest.bin, or
// avatar/manifest.bin when no profile is in use.
std::filesystem::path ActiveManifestPath();

// Where the avatar editor keeps the outfits of player 1.
std::filesystem::path ActiveOutfitDir();

// The avatar items the game awarded to player 1 (see avatar/avatar_awards.h).
std::filesystem::path ActiveAvatarAwardsPath();

// Gives |profile| what the game kept for ReXGlue's default "User" profile
// before there were profiles here: its progress (the game's profile
// settings), achievements and saves, under |user_root| (app.user_root). Only
// once, and only to a profile that has no progress of its own yet.
void ClaimDefaultProfileData(const Profile& profile, const std::filesystem::path& user_root);

bool LoadPicture(const std::filesystem::path& dir, ProfilePicture* out);
bool SavePicture(const std::filesystem::path& dir, const ProfilePicture& picture);

std::string FormatXuid(uint64_t xuid);

}  // namespace dcc

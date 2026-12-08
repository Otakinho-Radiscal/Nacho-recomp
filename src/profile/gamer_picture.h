// nacho-recomp: the gamer picture each profile shows.
//
// A profile shows its avatar's picture, or a gamer picture: one of the
// pictures every Xbox 360 came with (tools/prepare_gamerpics.py takes them
// from the system update into gamerpics/), or one the game awarded. The
// choice is kept in the profile's folder, with a copy of the picture, so the
// "Who's playing?" screen shows it before the game runs:
//
//   gamerpic.txt   the picture's key, or "avatar"
//   gamerpic.png   the picture, 64x64
//   gamerpics.txt  the keys of the pictures the game awarded
//
// A key is what the console keeps in a profile (XPROFILE_GAMERCARD_PICTURE_KEY):
// the title ID, then the IDs of the big and the small picture, in 24 hex digits,
// as fffe07d1 00020007 00010007.

#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace dcc::gamerpic {

constexpr uint32_t kDashboardTitleId = 0xFFFE07D1;

// The key of a title's picture.
std::string Key(uint32_t title_id, uint32_t picture_id);

// The title and picture of a key; false when it isn't one.
bool ParseKey(const std::string& key, uint32_t* title_id, uint32_t* picture_id);

struct Picture {
  std::string key;           // empty: the avatar's picture
  std::vector<uint8_t> png;  // 64x64
};

// The console's pictures in gamerpics/, in their order. Read once.
const std::vector<Picture>& ConsolePictures();

// Where the console's pictures are looked for (or would be).
std::filesystem::path ConsoleDir();

// The folder of the active profile (avatar/ when no profile is in use).
std::filesystem::path ActiveDir();

// The gamer picture a profile shows; false when it shows its avatar.
bool LoadChosen(const std::filesystem::path& dir, Picture* out);

// Makes |picture| what the profile shows; an empty key gives it its avatar back.
bool Choose(const std::filesystem::path& dir, const Picture& picture);

// The keys of the pictures the game gave a profile.
std::vector<std::string> Awarded(const std::filesystem::path& dir);

// Keeps a picture the game gave the active profile, and tells the listener
// once; false when the profile had it already.
bool Award(uint32_t title_id, uint32_t picture_id);

// Called with the title and picture when the game gives one (any thread).
void OnAwarded(std::function<void(uint32_t title_id, uint32_t picture_id)> listener);

}  // namespace dcc::gamerpic

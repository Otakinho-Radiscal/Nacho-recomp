// nacho-recomp: the local leaderboards, from the progress each profile has saved.
//
// Without Xbox LIVE the game's Leaderboards screen never opens, but each profile's progress keeps
// its best time of each of the game's 15 levels (USA, Europe and Japan, 5 each). The game writes
// that progress as a profile setting (0x63E83FFF): ReXGlue keeps it in
// user/58410A71/profile/<name>/63E83FFF. Its first 8 bytes are the profile's XUID, then three
// floats (the volumes), then a pair of words for each level: the best time in milliseconds
// (0xFFFFFFFF when there is none) and a byte that is 1 when the level has no time. The guide
// ranks every profile's time of each level.
//
// The levels of the City Lights DLC (Las Vegas and London) and Hard Japan are kept elsewhere, in
// the title update's dcc_game_progress save, which the game encrypts: they are not shown yet.

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace dcc::leaderboards {

constexpr int kLevels = 15;
constexpr int kLevelsPerRegion = 5;

// A profile's best time of a level.
struct Entry {
  std::string gamertag;
  uint64_t xuid = 0;
  uint32_t time_ms = 0;
};

// Each level's times, the fastest first; a level nobody finished has none.
using Board = std::array<std::vector<Entry>, kLevels>;

// Reads every profile's progress under |user_root| (ReXGlue's user folder). Progress whose XUID
// is none of the profiles' (the default "User" profile of before there were profiles) is left out.
Board Load(const std::filesystem::path& user_root);

// The best times of one saved progress (63E83FFF), 0 where there is none. False when it is not
// the game's progress.
bool ParseProgress(const std::vector<uint8_t>& data, uint64_t* xuid,
                   std::array<uint32_t, kLevels>* times);

// "0:34.84": minutes, seconds and hundredths, as the game shows a time.
std::string FormatTime(uint32_t ms);

}  // namespace dcc::leaderboards

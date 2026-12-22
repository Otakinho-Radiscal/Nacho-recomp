// nacho-recomp: the local leaderboards (see leaderboards.h).

#include "leaderboards.h"

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <map>

#include <rex/logging/log_category.h>

#include "profile_store.h"

namespace dcc::leaderboards {
namespace {

constexpr size_t kXuidOffset = 0;
constexpr size_t kTimesOffset = 0x14;  // after the XUID and the three volumes
constexpr size_t kPairSize = 8;
constexpr size_t kProgressSize = kTimesOffset + kLevels * kPairSize;
constexpr uint32_t kNoTime = 0xFFFFFFFF;

uint32_t ReadBe32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
}

std::vector<uint8_t> ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

}  // namespace

bool ParseProgress(const std::vector<uint8_t>& data, uint64_t* xuid,
                   std::array<uint32_t, kLevels>* times) {
  if (data.size() < kProgressSize) {
    return false;
  }
  *xuid = uint64_t(ReadBe32(data.data() + kXuidOffset)) << 32 |
          ReadBe32(data.data() + kXuidOffset + 4);
  for (int i = 0; i < kLevels; ++i) {
    const uint8_t* pair = data.data() + kTimesOffset + size_t(i) * kPairSize;
    const uint32_t time = ReadBe32(pair);
    const bool none = pair[4] != 0;  // the game's "no time" byte
    // A time over an hour is no time the game would keep.
    (*times)[size_t(i)] = (none || time == kNoTime || time == 0 || time >= 3600000) ? 0 : time;
  }
  return true;
}

Board Load(const std::filesystem::path& user_root) {
  Board board;
  std::map<uint64_t, std::string> gamertags;
  for (const Profile& profile : ListProfiles()) {
    gamertags[profile.xuid] = profile.gamertag;
  }

  // A profile renamed keeps its XUID: its best time of each level is the best of its folders.
  std::map<uint64_t, std::array<uint32_t, kLevels>> best;
  std::error_code ec;
  const std::filesystem::path root = user_root / "58410A71" / "profile";
  for (const auto& item : std::filesystem::directory_iterator(root, ec)) {
    if (!item.is_directory(ec)) {
      continue;
    }
    uint64_t xuid = 0;
    std::array<uint32_t, kLevels> times{};
    if (!ParseProgress(ReadFile(item.path() / "63E83FFF"), &xuid, &times) ||
        !gamertags.contains(xuid)) {
      continue;
    }
    auto [it, fresh] = best.try_emplace(xuid, times);
    if (!fresh) {
      for (int i = 0; i < kLevels; ++i) {
        uint32_t& kept = it->second[size_t(i)];
        const uint32_t time = times[size_t(i)];
        if (time && (!kept || time < kept)) {
          kept = time;
        }
      }
    }
  }

  for (const auto& [xuid, times] : best) {
    for (int i = 0; i < kLevels; ++i) {
      if (times[size_t(i)]) {
        board[size_t(i)].push_back({gamertags[xuid], xuid, times[size_t(i)]});
      }
    }
  }
  for (auto& level : board) {
    std::stable_sort(level.begin(), level.end(), [](const Entry& a, const Entry& b) {
      return a.time_ms != b.time_ms ? a.time_ms < b.time_ms : a.gamertag < b.gamertag;
    });
  }
  return board;
}

std::string FormatTime(uint32_t ms) {
  const uint32_t minutes = ms / 60000;
  const uint32_t seconds = ms / 1000 % 60;
  const uint32_t hundredths = ms % 1000 / 10;
  return std::format("{}:{:02}.{:02}", minutes, seconds, hundredths);
}

}  // namespace dcc::leaderboards

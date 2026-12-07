// nacho-recomp: the local profiles (see profile_store.h).

#include "profile_store.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <random>
#include <sstream>

#include <rex/logging/log_category.h>

#include "../avatar/avatar_profile.h"
#include "../avatar/xam_avatar_assets.h"

namespace dcc {
namespace {

std::mutex active_mutex;
std::optional<Profile> active;

constexpr char kPictureMagic[4] = {'D', 'C', 'C', 'T'};

std::string Lower(std::string text) {
  for (char& c : text) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

std::string Trim(const std::string& text) {
  const size_t begin = text.find_first_not_of(" \t\r\n");
  if (begin == std::string::npos) {
    return {};
  }
  const size_t end = text.find_last_not_of(" \t\r\n");
  return text.substr(begin, end - begin + 1);
}

// key = "value" lines; anything else is ignored.
std::optional<Profile> ReadProfile(const std::filesystem::path& dir) {
  std::ifstream in(dir / "profile.toml");
  if (!in) {
    return std::nullopt;
  }
  Profile profile;
  profile.dir = dir;
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos || Trim(line).starts_with('#')) {
      continue;
    }
    const std::string key = Trim(line.substr(0, eq));
    std::string value = Trim(line.substr(eq + 1));
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
      value = value.substr(1, value.size() - 2);
    }
    if (key == "gamertag") {
      profile.gamertag = value;
    } else if (key == "xuid") {
      try {
        profile.xuid = std::stoull(value, nullptr, 16);
      } catch (...) {
        profile.xuid = 0;
      }
    }
  }
  if (profile.gamertag.empty() || profile.xuid == 0) {
    REXLOG_WARN("Profiles: '{}' has no gamertag or XUID, skipped", (dir / "profile.toml").string());
    return std::nullopt;
  }
  return profile;
}

bool WriteProfile(const Profile& profile) {
  std::ofstream out(profile.dir / "profile.toml", std::ios::trunc);
  out << "gamertag = \"" << profile.gamertag << "\"\n";
  out << "xuid = \"" << FormatXuid(profile.xuid) << "\"\n";
  return bool(out);
}

uint64_t NewOfflineXuid() {
  std::random_device device;
  std::mt19937_64 random(uint64_t(device()) << 32 ^ device());
  // Offline profiles are E000 followed by 48 bits; a title rejects bits 54
  // and 55 (mask 0x00C0000000000000), which stay clear.
  uint64_t xuid = 0;
  while ((xuid & 0x0000FFFFFFFFFFFFull) == 0) {
    xuid = 0xE000000000000000ull | (random() & 0x0000FFFFFFFFFFFFull);
  }
  return xuid;
}

}  // namespace

std::string FormatXuid(uint64_t xuid) {
  char text[17];
  std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(xuid));
  return text;
}

std::filesystem::path ProfilesDir() {
  if (const char* env = std::getenv("DCC_PROFILES_DIR")) {
    return env;
  }
  // Next to the avatar folder (the one with AvatarAssetPack.toc).
  return AvatarPackPath().parent_path().parent_path() / "profiles";
}

bool ValidGamertag(const std::string& gamertag, std::string* error) {
  auto fail = [&](const char* why) {
    if (error) {
      *error = why;
    }
    return false;
  };
  if (gamertag.empty() || gamertag.size() > 15) {
    return fail("A gamertag has 1 to 15 characters.");
  }
  if (!std::isalpha(static_cast<unsigned char>(gamertag.front()))) {
    return fail("A gamertag starts with a letter.");
  }
  for (char c : gamertag) {
    if (!std::isalnum(static_cast<unsigned char>(c)) && c != ' ') {
      return fail("A gamertag has only letters, digits and spaces.");
    }
  }
  if (gamertag.back() == ' ' || gamertag.find("  ") != std::string::npos) {
    return fail("A gamertag can't end with a space or have two in a row.");
  }
  for (const Profile& profile : ListProfiles()) {
    if (Lower(profile.gamertag) == Lower(gamertag)) {
      return fail("There is a profile with that gamertag already.");
    }
  }
  return true;
}

std::vector<Profile> ListProfiles() {
  std::vector<Profile> profiles;
  std::error_code ec;
  const auto root = ProfilesDir();
  if (!std::filesystem::is_directory(root, ec)) {
    return profiles;
  }
  for (const auto& item : std::filesystem::directory_iterator(root, ec)) {
    if (item.is_directory(ec)) {
      if (auto profile = ReadProfile(item.path())) {
        profiles.push_back(std::move(*profile));
      }
    }
  }
  std::sort(profiles.begin(), profiles.end(), [](const Profile& a, const Profile& b) {
    return Lower(a.gamertag) < Lower(b.gamertag);
  });
  return profiles;
}

std::optional<Profile> CreateProfile(const std::string& gamertag, const uint8_t* manifest,
                                     std::string* error) {
  if (!ValidGamertag(gamertag, error)) {
    return std::nullopt;
  }
  Profile profile;
  profile.gamertag = gamertag;
  profile.xuid = NewOfflineXuid();
  profile.dir = ProfilesDir() / gamertag;
  std::error_code ec;
  std::filesystem::create_directories(profile.dir, ec);
  if (ec || !WriteProfile(profile)) {
    if (error) {
      *error = "Could not write " + (profile.dir / "profile.toml").string();
    }
    return std::nullopt;
  }
  std::array<uint8_t, xe::kernel::xam::avatar::kManifestSize> avatar{};
  bool have_avatar = false;
  if (manifest) {
    std::memcpy(avatar.data(), manifest, avatar.size());
    have_avatar = true;
  } else {
    have_avatar = xe::kernel::xam::avatar::RandomManifests(avatar.data(), 1, 3);
  }
  if (have_avatar) {
    std::ofstream out(profile.dir / "manifest.bin", std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(avatar.data()), avatar.size());
  }
  REXLOG_INFO("Profiles: created '{}' ({})", profile.gamertag, FormatXuid(profile.xuid));
  return profile;
}

bool DeleteProfile(const Profile& profile, std::string* error) {
  std::error_code ec;
  std::filesystem::remove_all(profile.dir, ec);
  if (ec) {
    if (error) {
      *error = ec.message();
    }
    return false;
  }
  REXLOG_INFO("Profiles: deleted '{}'", profile.gamertag);
  return true;
}

void SetActiveProfile(const Profile& profile) {
  {
    std::lock_guard lock(active_mutex);
    active = profile;
  }
  std::error_code ec;
  std::filesystem::create_directories(ProfilesDir(), ec);
  std::ofstream(ProfilesDir() / "last.txt", std::ios::trunc) << profile.gamertag << "\n";
}

const Profile* ActiveProfile() {
  std::lock_guard lock(active_mutex);
  return active ? &*active : nullptr;
}

std::string LastProfile() {
  std::ifstream in(ProfilesDir() / "last.txt");
  std::string line;
  std::getline(in, line);
  return Trim(line);
}

std::filesystem::path ActiveManifestPath() {
  if (const Profile* profile = ActiveProfile()) {
    return profile->dir / "manifest.bin";
  }
  return AvatarDir() / "manifest.bin";
}

std::filesystem::path ActiveOutfitDir() {
  if (const Profile* profile = ActiveProfile()) {
    return profile->dir / "outfits";
  }
  return AvatarDir() / "outfits";
}

std::filesystem::path ActiveAvatarAwardsPath() {
  if (const Profile* profile = ActiveProfile()) {
    return profile->dir / "avatar_awards.txt";
  }
  return AvatarDir() / "avatar_awards.txt";
}

void ClaimDefaultProfileData(const Profile& profile, const std::filesystem::path& user_root) {
  constexpr const char* kTitleId = "58410A71";
  constexpr const char* kDefaultXuid = "B13EBABEBABEBABE";
  std::error_code ec;
  const auto marker = ProfilesDir() / ".default_claimed";
  if (user_root.empty() || std::filesystem::exists(marker, ec)) {
    return;
  }
  const auto settings_from = user_root / kTitleId / "profile" / "User";
  const auto settings_to = user_root / kTitleId / "profile" / profile.gamertag;
  const auto achievements_from = user_root / "achievements" / (std::string(kTitleId) + ".toml");
  const auto saves_from = user_root / kDefaultXuid / kTitleId;
  const bool has_default = std::filesystem::exists(settings_from, ec) ||
                           std::filesystem::exists(achievements_from, ec) ||
                           std::filesystem::exists(saves_from, ec);
  if (!has_default) {
    return;
  }
  // A profile that has played already keeps its own progress.
  if (std::filesystem::exists(settings_to, ec)) {
    return;
  }
  const auto copy = [&](const std::filesystem::path& from, const std::filesystem::path& to) {
    std::error_code copy_ec;
    if (!std::filesystem::exists(from, copy_ec) || std::filesystem::exists(to, copy_ec)) {
      return;
    }
    std::filesystem::create_directories(to.parent_path(), copy_ec);
    std::filesystem::copy(from, to, std::filesystem::copy_options::recursive, copy_ec);
    if (copy_ec) {
      REXLOG_WARN("Profiles: could not copy '{}' to '{}': {}", from.string(), to.string(),
                  copy_ec.message());
    }
  };
  copy(settings_from, settings_to);
  copy(achievements_from,
       user_root / "achievements" / FormatXuid(profile.xuid) / (std::string(kTitleId) + ".toml"));
  copy(saves_from, user_root / FormatXuid(profile.xuid) / kTitleId);
  std::filesystem::create_directories(ProfilesDir(), ec);
  std::ofstream(marker, std::ios::trunc) << profile.gamertag << "\n";
  REXLOG_INFO("Profiles: '{}' takes the progress, achievements and saves of the default profile",
              profile.gamertag);
}

bool LoadPicture(const std::filesystem::path& dir, ProfilePicture* out) {
  std::ifstream in(dir / "avatar.thumb", std::ios::binary);
  char magic[4];
  uint32_t size[3];
  if (!in.read(magic, 4) || std::memcmp(magic, kPictureMagic, 4) != 0 ||
      !in.read(reinterpret_cast<char*>(size), sizeof(size))) {
    return false;
  }
  const uint32_t width = size[0], height = size[1];
  if (width == 0 || height == 0 || width > 2048 || height > 2048) {
    return false;
  }
  out->width = int(width);
  out->height = int(height);
  out->rgba.resize(size_t(width) * height * 4);
  return bool(in.read(reinterpret_cast<char*>(out->rgba.data()), std::streamsize(out->rgba.size())));
}

bool SavePicture(const std::filesystem::path& dir, const ProfilePicture& picture) {
  if (picture.width <= 0 || picture.height <= 0 ||
      picture.rgba.size() < size_t(picture.width) * picture.height * 4) {
    return false;
  }
  std::ofstream out(dir / "avatar.thumb", std::ios::binary | std::ios::trunc);
  const uint32_t size[3] = {uint32_t(picture.width), uint32_t(picture.height), 0};
  out.write(kPictureMagic, 4);
  out.write(reinterpret_cast<const char*>(size), sizeof(size));
  out.write(reinterpret_cast<const char*>(picture.rgba.data()),
            std::streamsize(size_t(picture.width) * picture.height * 4));
  return bool(out);
}

}  // namespace dcc

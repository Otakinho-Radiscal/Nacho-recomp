// nacho-recomp: the gamer picture each profile shows (see gamer_picture.h).

#include "gamer_picture.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <mutex>

#include <rex/kernel/thread_registry.h>
#include <rex/kernel/types/status.h>
#include <rex/kernel/title_paths.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/module.h>
#include <rex/ppc/hook.h>
#include <rex/string/text.h>

#include "../avatar/avatar_profile.h"
#include "profile_store.h"

namespace dcc::gamerpic {
namespace {

std::string Lower(std::string text) {
  for (char& c : text) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return text;
}

std::string FirstLine(const std::filesystem::path& path) {
  std::ifstream in(path);
  std::string line;
  std::getline(in, line);
  line.erase(std::remove_if(line.begin(), line.end(),
                            [](char c) { return std::isspace(static_cast<unsigned char>(c)); }),
             line.end());
  return Lower(line);
}

std::vector<uint8_t> ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
}

bool IsPng(const std::vector<uint8_t>& data) {
  static constexpr uint8_t kMagic[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  return data.size() > 8 && std::equal(std::begin(kMagic), std::end(kMagic), data.begin());
}

std::mutex mutex;  // the files of the profiles, the console's pictures, the listener
std::function<void(uint32_t, uint32_t)> listener;

}  // namespace

std::string Key(uint32_t title_id, uint32_t picture_id) {
  picture_id &= 0xFFFF;
  return std::format("{:08x}{:08x}{:08x}", title_id, 0x20000u | picture_id, 0x10000u | picture_id);
}

bool ParseKey(const std::string& key, uint32_t* title_id, uint32_t* picture_id) {
  if (key.size() != 24 ||
      !std::all_of(key.begin(), key.end(), [](char c) { return std::isxdigit(uint8_t(c)); })) {
    return false;
  }
  const uint32_t title = uint32_t(std::strtoul(key.substr(0, 8).c_str(), nullptr, 16));
  const uint32_t big = uint32_t(std::strtoul(key.substr(8, 8).c_str(), nullptr, 16));
  if ((big >> 16) != 2) {
    return false;
  }
  if (title_id) {
    *title_id = title;
  }
  if (picture_id) {
    *picture_id = big & 0xFFFF;
  }
  return true;
}

std::filesystem::path ConsoleDir() {
  std::vector<std::filesystem::path> dirs;
  if (const char* env = std::getenv("DCC_GAMERPICS_DIR")) {
    dirs.emplace_back(env);
  }
  std::error_code ec;
  dirs.emplace_back(std::filesystem::current_path(ec) / "gamerpics");
  if (auto* runtime = REX_RUNTIME()) {
    const auto root = runtime->GetTitlePaths().game_root.Get();
    if (!root.empty()) {
      std::filesystem::path game = std::filesystem::absolute(root, ec).lexically_normal();
      if (!game.has_filename()) {
        game = game.parent_path();  // "assets/"
      }
      dirs.emplace_back(game.parent_path() / "gamerpics");
    }
  }
  for (const auto& dir : dirs) {
    if (std::filesystem::is_directory(dir, ec)) {
      return dir;
    }
  }
  return dirs.front();
}

const std::vector<Picture>& ConsolePictures() {
  static std::vector<Picture> pictures;
  static bool read = false;
  std::lock_guard lock(mutex);
  if (read) {
    return pictures;
  }
  read = true;
  const std::filesystem::path dir = ConsoleDir();
  std::error_code ec;
  for (const auto& item : std::filesystem::directory_iterator(dir, ec)) {
    if (!item.is_regular_file(ec) || Lower(item.path().extension().string()) != ".png") {
      continue;
    }
    Picture picture;
    picture.key = Lower(item.path().stem().string());
    uint32_t title = 0;
    if (!ParseKey(picture.key, &title, nullptr)) {
      continue;
    }
    picture.png = ReadFile(item.path());
    if (IsPng(picture.png)) {
      pictures.push_back(std::move(picture));
    }
  }
  std::sort(pictures.begin(), pictures.end(),
            [](const Picture& a, const Picture& b) { return a.key < b.key; });
  REXLOG_INFO("Gamer pictures: {} from the console in {}", pictures.size(),
              rex::string::PathToUTF8(dir));
  return pictures;
}

std::filesystem::path ActiveDir() {
  if (const Profile* profile = ActiveProfile()) {
    return profile->dir;
  }
  return AvatarDir();
}

bool LoadChosen(const std::filesystem::path& dir, Picture* out) {
  std::lock_guard lock(mutex);
  const std::string key = FirstLine(dir / "gamerpic.txt");
  if (key.empty() || key == "avatar") {
    return false;
  }
  std::vector<uint8_t> png = ReadFile(dir / "gamerpic.png");
  if (!IsPng(png)) {
    return false;
  }
  out->key = key;
  out->png = std::move(png);
  return true;
}

bool Choose(const std::filesystem::path& dir, const Picture& picture) {
  std::lock_guard lock(mutex);
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (picture.key.empty()) {
    std::filesystem::remove(dir / "gamerpic.png", ec);
    std::ofstream(dir / "gamerpic.txt", std::ios::trunc) << "avatar\n";
    REXLOG_INFO("Gamer pictures: {} shows its avatar", rex::string::PathToUTF8(dir));
    return true;
  }
  if (!IsPng(picture.png)) {
    return false;
  }
  {
    std::ofstream png(dir / "gamerpic.png", std::ios::binary | std::ios::trunc);
    png.write(reinterpret_cast<const char*>(picture.png.data()), std::streamsize(picture.png.size()));
    if (!png) {
      REXLOG_ERROR("Gamer pictures: could not write {}",
                   rex::string::PathToUTF8(dir / "gamerpic.png"));
      return false;
    }
  }
  std::ofstream(dir / "gamerpic.txt", std::ios::trunc) << picture.key << "\n";
  REXLOG_INFO("Gamer pictures: {} shows {}", rex::string::PathToUTF8(dir), picture.key);
  return true;
}

std::vector<std::string> Awarded(const std::filesystem::path& dir) {
  std::lock_guard lock(mutex);
  std::vector<std::string> keys;
  std::ifstream in(dir / "gamerpics.txt");
  for (std::string line; std::getline(in, line);) {
    line = Lower(line);
    line.erase(std::remove_if(line.begin(), line.end(),
                              [](char c) { return std::isspace(static_cast<unsigned char>(c)); }),
               line.end());
    if (ParseKey(line, nullptr, nullptr)) {
      keys.push_back(line);
    }
  }
  return keys;
}

bool Award(uint32_t title_id, uint32_t picture_id) {
  const std::filesystem::path dir = ActiveDir();
  const std::string key = Key(title_id, picture_id);
  const auto owned = Awarded(dir);
  if (std::find(owned.begin(), owned.end(), key) != owned.end()) {
    return false;
  }
  std::function<void(uint32_t, uint32_t)> tell;
  {
    std::lock_guard lock(mutex);
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    std::ofstream out(dir / "gamerpics.txt", std::ios::app);
    out << key << '\n';
    if (!out) {
      REXLOG_ERROR("Gamer pictures: could not write {}",
                   rex::string::PathToUTF8(dir / "gamerpics.txt"));
      return false;
    }
    tell = listener;
  }
  const Profile* profile = ActiveProfile();
  REXLOG_INFO("Gamer pictures: picture {} of {:08X} awarded to {}", picture_id, title_id,
              profile ? profile->gamertag : std::string("the default profile"));
  if (tell) {
    tell(title_id, picture_id);
  }
  return true;
}

void OnAwarded(std::function<void(uint32_t title_id, uint32_t picture_id)> callback) {
  std::lock_guard lock(mutex);
  listener = std::move(callback);
}

}  // namespace dcc::gamerpic

namespace {

// XUserAwardGamerPicture (the title's copy, sub_82264220) calls
// XamWriteGamerTile(user index, 0, big picture ID, small picture ID, 1,
// overlapped), the picture IDs from the game's own title data. ReXGlue's
// XamWriteGamerTile does nothing; here the picture is kept in player 1's
// profile, the one the port's profiles are for.
u32 XamWriteGamerTile(u32 user_index, u32 title_id, u32 big_id, u32 small_id, u32 /*flags*/,
                      u32 overlapped) {
  uint32_t title = title_id;
  if (!title) {
    if (auto* runtime = REX_RUNTIME()) {
      title = runtime->GetTitleID();
    }
  }
  REXLOG_INFO("XamWriteGamerTile(user {}, title {:08X}, pictures {:08X} and {:08X})", user_index,
              title, big_id, small_id);
  if (user_index == 0 && title && (big_id >> 16) == 2) {
    dcc::gamerpic::Award(title, big_id & 0xFFFF);
  }
  if (!overlapped) {
    return rex::kernel::X_ERROR_SUCCESS;
  }
  auto* dispatcher = rex::AppInterfaces::Get<rex::kernel::IOverlappedDispatcher>();
  if (!dispatcher) {
    return rex::kernel::X_ERROR_SUCCESS;
  }
  dispatcher->Complete(overlapped, {.result = rex::kernel::X_ERROR_SUCCESS});
  return rex::kernel::X_ERROR_IO_PENDING;
}

}  // namespace

REX_EXPORT(__imp__XamWriteGamerTile, XamWriteGamerTile)

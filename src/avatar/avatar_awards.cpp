// nacho-recomp: the avatar items the game awards (see avatar_awards.h).

#include "avatar_awards.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <mutex>
#include <system_error>

#include <rex/filesystem/file_system_factory.h>
#include <rex/filesystem/stfs.h>
#include <rex/logging/log_category.h>
#include <rex/module.h>
#include <rex/ppc/hook.h>
#include <rex/string/text.h>

#include "../profile/profile_store.h"
#include "dcc_funcs.h"

namespace dcc::avatar_awards {
namespace {

using rex::filesystem::ContainerNode;
using rex::filesystem::IContainerImage;

std::vector<Award> awards;
std::mutex owned_mutex;

uint32_t LoadBe32(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3];
}

std::optional<std::vector<uint8_t>> ReadNode(const IContainerImage& image,
                                             const ContainerNode& node) {
  std::vector<uint8_t> bytes(size_t(node.info.size));
  size_t done = 0;
  while (done < bytes.size()) {
    auto read = image.Read(node, done, std::span<uint8_t>(bytes).subspan(done));
    if (!read || *read == 0) {
      return std::nullopt;
    }
    done += *read;
  }
  return bytes;
}

const ContainerNode* Child(const IContainerImage& image, const ContainerNode& dir,
                           std::string_view name) {
  for (const uint32_t index : dir.children) {
    const ContainerNode& node = image.GetNodes()[index];
    if (std::equal(node.info.name.begin(), node.info.name.end(), name.begin(), name.end(),
                   [](char a, char b) { return std::tolower(uint8_t(a)) == std::tolower(uint8_t(b)); })) {
      return &node;
    }
  }
  return nullptr;
}

// One item package (content type 0x9000): the asset ID and name from its header, the STRB file.
std::optional<Award> ReadItem(rex::filesystem::IFileSystemFactory& factory,
                              const std::filesystem::path& path) {
  auto opened = factory.OpenContainer(path);
  if (!opened) {
    REXLOG_WARN("Avatar awards: {} doesn't open, {}", rex::string::PathToUTF8(path.filename()),
                opened.error().message);
    return std::nullopt;
  }
  const IContainerImage& image = **opened;
  const auto* header = image.GetHeader();
  const ContainerNode* file = Child(image, image.GetRoot(), "asset_V2.bin");
  if (!header || !file) {
    return std::nullopt;
  }
  Award award;
  std::memcpy(award.id.data(), header->metadata.metadata_v2.avatar_asset_data.asset_id, 16);
  award.mask = LoadBe32(award.id.data());
  award.award = uint16_t(award.id[4] << 8 | award.id[5]);
  award.name = rex::string::ToUTF8(header->metadata.GetDisplayName(rex::kernel::XLanguage::kEnglish));
  auto asset = ReadNode(image, *file);
  if (!asset || asset->size() < 4 || std::memcmp(asset->data(), "STRB", 4)) {
    return std::nullopt;
  }
  award.asset = std::move(*asset);
  return award;
}

std::string IdText(const uint8_t* id) {
  std::string text;
  char hex[3];
  for (int i = 0; i < 16; ++i) {
    std::snprintf(hex, sizeof(hex), "%02X", id[i]);
    text += hex;
  }
  return text;
}

// The asset IDs in the active profile's avatar_awards.txt, one per line.
std::vector<std::string> ReadOwned() {
  std::vector<std::string> ids;
  std::ifstream in(ActiveAvatarAwardsPath());
  for (std::string line; std::getline(in, line);) {
    line.erase(std::remove_if(line.begin(), line.end(), [](char c) { return std::isspace(uint8_t(c)); }),
               line.end());
    std::transform(line.begin(), line.end(), line.begin(), [](char c) { return char(std::toupper(uint8_t(c))); });
    if (line.size() == 32) {
      ids.push_back(line);
    }
  }
  return ids;
}

}  // namespace

void Load(const std::filesystem::path& package, uint32_t title_id) {
  awards.clear();
  std::error_code ec;
  if (package.empty() || !std::filesystem::is_regular_file(package, ec)) {
    return;
  }
  auto* factory = REX_INTERFACE(rex::filesystem::IFileSystemFactory);
  if (!factory) {
    return;
  }
  auto opened = factory->OpenContainer(package);
  if (!opened) {
    REXLOG_WARN("Avatar awards: {} doesn't open, {}", rex::string::PathToUTF8(package),
                opened.error().message);
    return;
  }
  // The item packages are opened from files, so they are copied out for a moment.
  const std::filesystem::path scratch =
      std::filesystem::temp_directory_path(ec) / "nacho-recomp-avatar-awards";
  std::filesystem::remove_all(scratch, ec);
  if (auto extracted = (*opened)->Extract(scratch); !extracted) {
    REXLOG_WARN("Avatar awards: {} doesn't extract, {}", rex::string::PathToUTF8(package),
                extracted.error().message);
    return;
  }
  for (const auto& item : std::filesystem::directory_iterator(scratch, ec)) {
    if (!item.is_regular_file(ec)) {
      continue;
    }
    auto award = ReadItem(*factory, item.path());
    if (!award || LoadBe32(award->id.data() + 12) != title_id || (award->id[6] & 0xF) != 1) {
      continue;
    }
    REXLOG_INFO("Avatar awards: '{}' (award {}, {})", award->name, award->award,
                IdText(award->id.data()));
    awards.push_back(std::move(*award));
  }
  std::filesystem::remove_all(scratch, ec);
}

const Award* Find(const uint8_t* id) {
  for (const Award& award : awards) {
    if (!std::memcmp(award.id.data(), id, 16)) {
      return &award;
    }
  }
  return nullptr;
}

std::optional<std::span<const uint8_t>> FindAsset(const uint8_t* id) {
  if (const Award* award = Find(id)) {
    return std::span<const uint8_t>(award->asset);
  }
  return std::nullopt;
}

std::vector<const Award*> Owned() {
  std::lock_guard lock(owned_mutex);
  std::vector<const Award*> owned;
  for (const std::string& text : ReadOwned()) {
    for (const Award& award : awards) {
      if (IdText(award.id.data()) == text) {
        owned.push_back(&award);
      }
    }
  }
  return owned;
}

void Grant(uint32_t number) {
  const auto award = std::find_if(awards.begin(), awards.end(),
                                  [&](const Award& a) { return a.award == number; });
  if (award == awards.end()) {
    REXLOG_WARN("Avatar awards: the game awarded item {}, which update/AvatarAwards doesn't have",
                number);
    return;
  }
  std::lock_guard lock(owned_mutex);
  const std::string text = IdText(award->id.data());
  auto owned = ReadOwned();
  if (std::find(owned.begin(), owned.end(), text) != owned.end()) {
    return;
  }
  const std::filesystem::path path = ActiveAvatarAwardsPath();
  std::error_code ec;
  std::filesystem::create_directories(path.parent_path(), ec);
  std::ofstream out(path, std::ios::app);
  out << text << '\n';
  if (!out) {
    REXLOG_ERROR("Avatar awards: could not write {}", rex::string::PathToUTF8(path));
    return;
  }
  const Profile* profile = ActiveProfile();
  REXLOG_INFO("Avatar awards: '{}' awarded to {}", award->name,
              profile ? profile->gamertag : std::string("the default profile"));
}

}  // namespace dcc::avatar_awards

#if DCC_TITLE_UPDATE
// XUserAwardAvatarAssets (the title's copy, which sends XGI message 0xB0071): count, then
// XUSER_AVATARASSET entries {user index, award number}, then the overlapped. ReXGlue answers the
// message without doing anything, so the award is kept here first. The profiles are player 1's.
REX_HOOK_RAW(sub_82263E10) {
  const u32 count = ctx.r3.u32;
  const u32 assets = ctx.r4.u32;
  for (u32 i = 0; assets && i < count && i < 16; ++i) {
    const u32 user = REX_LOAD_U32(assets + i * 8);
    const u32 award = REX_LOAD_U32(assets + i * 8 + 4);
    if (user == 0) {
      dcc::avatar_awards::Grant(award);
    }
  }
  __imp__sub_82263E10(ctx, base);
}
#endif

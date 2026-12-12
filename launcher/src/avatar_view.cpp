// nacho-recomp launcher: the player's avatar in 3D (see avatar_view.h).

#include "avatar_view.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <functional>
#include <map>
#include <span>
#include <string>
#include <utility>

#include "avatar_awards.h"
#include "ui/avatar_render.h"
#include "util/avatar_editing.h"
#include "xam_avatar_assets.h"

// --- What the avatar code needs from the port, without the game --------------

namespace {

std::mutex pack_mutex;
std::filesystem::path pack_path;

// Guest memory: host blocks at addresses of their own, from 0x10000000 up.
struct Block {
  uint32_t size;
  std::unique_ptr<uint8_t[]> bytes;
};
std::mutex memory_mutex;
std::map<uint32_t, Block> blocks;
uint32_t next_address = 0x10000000;

// The block holding |address|, if any.
std::map<uint32_t, Block>::iterator BlockAt(uint32_t address) {
  auto it = blocks.upper_bound(address);
  if (it == blocks.begin()) {
    return blocks.end();
  }
  --it;
  return address - it->first < it->second.size ? it : blocks.end();
}

std::mutex log_mutex;
std::function<void(char, const std::string&)> log_sink;

}  // namespace

namespace xe {

uint32_t GuestAlloc(uint32_t size, uint32_t alignment) {
  std::lock_guard lock(memory_mutex);
  alignment = std::max<uint32_t>(alignment, 16);
  const uint64_t base = (uint64_t(next_address) + alignment - 1) / alignment * alignment;
  if (!size || base + size >= 0xF0000000ull) {
    return 0;
  }
  auto bytes = std::make_unique<uint8_t[]>(size);  // zeroed
  blocks.emplace(uint32_t(base), Block{size, std::move(bytes)});
  next_address = uint32_t(base + size + 0x1000);  // a gap, for stray reads to miss
  return uint32_t(base);
}

void GuestFree(uint32_t address) {
  std::lock_guard lock(memory_mutex);
  blocks.erase(address);
  if (blocks.empty()) {
    next_address = 0x10000000;
  }
}

uint8_t* GuestPointer(uint32_t address) {
  std::lock_guard lock(memory_mutex);
  auto it = BlockAt(address);
  return it == blocks.end() ? nullptr : it->second.bytes.get() + (address - it->first);
}

bool GuestReadable(uint32_t address, uint32_t size) {
  std::lock_guard lock(memory_mutex);
  auto it = BlockAt(address);
  return size && it != blocks.end() && uint64_t(address - it->first) + size <= it->second.size;
}

void SetAvatarLog(std::function<void(char, const std::string&)> log) {
  std::lock_guard lock(log_mutex);
  log_sink = std::move(log);
}

void AvatarLog(char level, const std::string& line) {
  std::lock_guard lock(log_mutex);
  if (log_sink) {
    log_sink(level, line);
  }
}

}  // namespace xe

namespace dcc {

std::filesystem::path AvatarPackPath() {
  std::lock_guard lock(pack_mutex);
  return pack_path;
}

namespace avatar_awards {
// The items the game awards aren't read here (they live in the title
// update's AvatarAwards package): an avatar wearing one shows without it.
std::optional<std::span<const uint8_t>> FindAsset(const uint8_t*) { return std::nullopt; }
}  // namespace avatar_awards

}  // namespace dcc

// --- The view ------------------------------------------------------------------

namespace nacho {

namespace {

namespace avatar = xe::kernel::xam::avatar;

// The awarded items in |folder|: <asset ID>.strb, by their IDs.
avatar::HostAssetMap ReadAwards(const std::filesystem::path& folder) {
  avatar::HostAssetMap items;
  std::error_code ec;
  for (const auto& file : std::filesystem::directory_iterator(folder, ec)) {
    const std::string stem = file.path().stem().string();
    if (file.path().extension() != ".strb" || stem.size() != 32) {
      continue;
    }
    std::array<uint8_t, 16> id{};
    bool hex = true;
    for (size_t i = 0; i < 16 && hex; ++i) {
      unsigned value = 0;
      hex = std::sscanf(stem.c_str() + i * 2, "%2x", &value) == 1;
      id[i] = uint8_t(value);
    }
    std::ifstream in(file.path(), std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)), {});
    if (hex && bytes.size() > 4 && !std::memcmp(bytes.data(), "STRB", 4)) {
      items[id] = std::move(bytes);
    }
  }
  return items;
}

// The avatar code reads the pack from AvatarPackPath(), once: it has to be
// set before anything asks for a part.
void UsePack(const std::filesystem::path& pack) {
  std::lock_guard lock(pack_mutex);
  if (pack_path.empty()) {
    pack_path = pack;
  }
}

// Under a hat (a part covering the headwear but not the hair) the hair is
// its "(Hat)" cut, which each hair names at +0x9C of its TOC entry: what the
// port's avatar editor does (FitHairToHeadwear), from the console's.
void FitHairToHat(uint8_t* manifest) {
  namespace editing = xe::kernel::util::avatar_editing;
  namespace rules = xe::kernel::util::avatar_manifest;
  const int hair = editing::WornPart(manifest, editing::Kind::kHair);
  if (hair < 0) {
    return;
  }
  bool hat = false;
  for (uint32_t i = 0, n = rules::CountParts(manifest); i < n; ++i) {
    const uint32_t mask = rules::Mask(editing::PartRecord(manifest, int(i)));
    hat |= (mask & 0x40) && !(mask & 0x4);
  }
  if (!hat) {
    return;
  }
  uint8_t* worn = editing::PartRecord(manifest, hair);
  std::array<uint8_t, 16> id;
  for (const auto& entry : avatar::AssetCatalog(1)) {
    avatar::MakeStockId(id.data(), entry.mask, entry.index, entry.body_type);
    if (editing::SameId(id.data(), worn)) {
      if (!rules::IsNullId(entry.link_id.data())) {
        std::memcpy(worn, entry.link_id.data(), 16);
      }
      return;
    }
  }
}

}  // namespace

std::vector<uint8_t> AvatarView::WearItems(const std::filesystem::path& pack, std::vector<uint8_t> manifest,
                                           const std::vector<std::array<uint8_t, 16>>& items) {
  namespace editing = xe::kernel::util::avatar_editing;
  if (manifest.size() != avatar::kManifestSize) {
    return manifest;
  }
  UsePack(pack);
  const uint32_t body = avatar::ManifestBodyType(manifest.data());
  for (const auto& id : items) {
    if (!editing::IsWearing(manifest.data(), id.data())) {
      editing::WearItem(manifest.data(), id.data(), body ? body : 3);
    }
  }
  FitHairToHat(manifest.data());
  return manifest;
}

AvatarView::AvatarView() : thread_([this] { Run(); }) {}

AvatarView::~AvatarView() {
  {
    std::lock_guard lock(mutex_);
    stop_ = true;
  }
  wake_.notify_all();
  thread_.join();
}

void AvatarView::Show(const std::filesystem::path& pack, std::vector<uint8_t> manifest) {
  UsePack(pack);
  std::lock_guard lock(mutex_);
  if (manifest == wanted_ || (wanted_.empty() && manifest == manifest_)) {
    return;
  }
  // The one shown until now goes, frames and all.
  wanted_ = std::move(manifest);
  model_.reset();
  done_.reset();
  status_ = Status::kBuilding;
  wake_.notify_all();
}

void AvatarView::Rebuild() {
  std::lock_guard lock(mutex_);
  if (wanted_.empty() && !manifest_.empty()) {
    wanted_ = manifest_;
    status_ = Status::kBuilding;
    wake_.notify_all();
  }
}

AvatarView::Status AvatarView::status() const {
  std::lock_guard lock(mutex_);
  return status_;
}

double AvatarView::height() const {
  std::lock_guard lock(mutex_);
  return height_;
}

void AvatarView::Request(int width, int height, const Pose& pose) {
  std::lock_guard lock(mutex_);
  job_ = Job{width, height, pose};
  wake_.notify_all();
}

std::optional<AvatarView::Frame> AvatarView::Take() {
  std::lock_guard lock(mutex_);
  return std::exchange(done_, std::nullopt);
}

void AvatarView::Run() {
  std::unique_lock lock(mutex_);
  while (!stop_) {
    if (!wanted_.empty()) {
      std::vector<uint8_t> manifest = std::exchange(wanted_, {});
      lock.unlock();
      std::shared_ptr<const xe::ui::ConsoleAvatarModel> model;
      avatar::HostAvatar host;
      const avatar::HostAssetMap awards = ReadAwards(dcc::AvatarPackPath().parent_path() / "awards");
      if (manifest.size() == avatar::kManifestSize &&
          avatar::BuildHostAvatar(manifest.data(), &host, {}, &awards)) {
        model = xe::ui::PrepareConsoleAvatar(host);
      }
      lock.lock();
      manifest_ = std::move(manifest);
      if (wanted_.empty()) {
        model_ = std::move(model);
        height_ = model_ ? xe::ui::ConsoleAvatarHeight(*model_) : 0.0;
        status_ = model_ ? Status::kReady : Status::kFailed;
      }
      continue;
    }
    if (job_ && model_) {
      const Job job = *job_;
      job_.reset();
      auto model = model_;
      lock.unlock();
      xe::ui::ConsoleAvatarCamera camera;
      camera.zoom = job.pose.zoom;
      camera.focus = job.pose.focus;
      Frame frame;
      double scale = 1.0;
      xe::ui::AvatarImage image = xe::ui::RenderConsoleAvatar(
          *model, job.width, job.height, job.pose.time, job.pose.yaw, job.pose.wave, camera,
          &frame.ground, &scale);
      frame.width = image.width;
      frame.height = image.height;
      frame.rgba = std::move(image.rgba);
      lock.lock();
      if (model == model_) {  // not one Show has let go of since
        done_ = std::move(frame);
      }
      continue;
    }
    wake_.wait(lock);
  }
}

}  // namespace nacho

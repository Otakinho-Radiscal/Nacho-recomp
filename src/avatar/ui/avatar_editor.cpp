// nacho-recomp: the in-game avatar editor (see avatar_editor.h).
//
// The flow and the rules for what each choice does to the manifest come from
// Kixenia's console avatar editor (src/xenia/ui/console_avatar_editor_wx.cc,
// BSD, see src/avatar/LICENSE.kixenia); here it is drawn with ImGui over the
// game, the avatars are built and rendered on worker threads, and the
// game's controller reads are held back while it is open.

#include "avatar_editor.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <imgui.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>
#include <rex/ui/ui_system.h>

#include "../avatar_awards.h"
#include "../avatar_profile.h"
#include "../../profile/profile_store.h"
#include "../../ui/ui_common.h"
#include "../util/avatar_editing.h"
#include "../util/avatar_manifest.h"
#include "../xam_avatar_assets.h"
#include "avatar_render.h"

namespace avatar = xe::kernel::xam::avatar;
namespace editing = xe::kernel::util::avatar_editing;
namespace manifest_rules = xe::kernel::util::avatar_manifest;
using editing::Kind;
using xe::ui::AvatarImage;
using xe::ui::ConsoleAvatarCamera;
using xe::ui::ConsoleAvatarModel;

namespace {

using Manifest = std::vector<uint8_t>;
using ModelPtr = std::shared_ptr<const ConsoleAvatarModel>;

double Seconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// When the editor last drew a frame: the game's input is held back while
// that is recent, so a hidden editor never leaves the controllers dead.
std::atomic<double> last_draw{-1.0};

bool EditorOnScreen() {
  return Seconds() - last_draw.load() < 0.3;
}

// Player 1's controller as the game last read it (before the editor blanks
// it). The editor reads the pad from here: calling the input system from the
// UI thread can deadlock with a guest thread that holds it while the SDL
// driver waits for the UI thread.
std::atomic<uint64_t> pad_snapshot{0};

struct PadSnapshot {
  uint16_t buttons = 0;
  uint8_t left_trigger = 0, right_trigger = 0;
  int16_t thumb_lx = 0, thumb_ly = 0;
};

PadSnapshot ReadPad() {
  const uint64_t v = pad_snapshot.load();
  PadSnapshot pad;
  pad.buttons = uint16_t(v);
  pad.left_trigger = uint8_t(v >> 16);
  pad.right_trigger = uint8_t(v >> 24);
  pad.thumb_lx = int16_t(uint16_t(v >> 32));
  pad.thumb_ly = int16_t(uint16_t(v >> 48));
  return pad;
}

// --- Text ----------------------------------------------------------------------

bool portuguese = false;

const char* T(const char* en) {
  if (!portuguese) {
    return en;
  }
  static const std::unordered_map<std::string_view, const char*> kPt = {
      {"My avatar", "Meu avatar"},
      {"My features", "Minhas características"},
      {"My style", "Meu estilo"},
      {"Choose a new avatar", "Escolha um avatar novo"},
      {"Save and exit", "Salvar e sair"},
      {"Hairstyle", "Cabelo"},
      {"Face", "Rosto"},
      {"Facial hair", "Barba e bigode"},
      {"Facial features", "Marcas no rosto"},
      {"Eyes and eyebrows", "Olhos e sobrancelhas"},
      {"Eyes", "Olhos"},
      {"Eyebrows", "Sobrancelhas"},
      {"Mouth and chin", "Boca e queixo"},
      {"Mouth", "Boca"},
      {"Chin", "Queixo"},
      {"Ears", "Orelhas"},
      {"Nose", "Nariz"},
      {"Body size", "Tamanho do corpo"},
      {"Colours", "Cores"},
      {"Skin", "Pele"},
      {"Hair", "Cabelo"},
      {"Lips", "Lábios"},
      {"Eye shadow", "Sombra"},
      {"Headwear", "Chapéus"},
      {"Tops", "Partes de cima"},
      {"Bottoms", "Partes de baixo"},
      {"Shoes", "Calçados"},
      {"Accessories", "Acessórios"},
      {"Glasses", "Óculos"},
      {"Wristwear", "Pulseiras e relógios"},
      {"Gloves", "Luvas"},
      {"Rings", "Anéis"},
      {"Earrings", "Brincos"},
      {"Props", "Objetos"},
      {"Outfits", "Fantasias"},
      {"My outfits", "Meus visuais"},
      {"None", "Nenhum"},
      {"No eye shadow", "Sem sombra"},
      {"Another colour...", "Outra cor..."},
      {"Your own colour", "Sua cor"},
      {"Hue", "Matiz"},
      {"Saturation", "Saturação"},
      {"Brightness", "Brilho"},
      {"Height", "Altura"},
      {"Weight", "Peso"},
      {"Save this outfit", "Salvar este visual"},
      {"Outfit", "Visual"},
      {"Item", "Item"},
      {"Page %d of %d", "Página %d de %d"},
      {"A to keep it, B to go back", "A para ficar com ela, B para voltar"},
      {"Choose", "Escolher"},
      {"Exit", "Sair"},
      {"Back", "Voltar"},
      {"Undo", "Desfazer"},
      {"Turn", "Girar"},
      {"Page", "Página"},
      {"Mouse: click to choose, right click to go back, drag the avatar to turn it, scroll to zoom",
       "Mouse: clique para escolher, botão direito para voltar, arraste o avatar para girar, role "
       "para aproximar"},
      {"Yes", "Sim"},
      {"No", "Não"},
      {"OK", "OK"},
      {"Cancel", "Cancelar"},
      {"Save", "Salvar"},
      {"Wear", "Vestir"},
      {"Delete outfit", "Apagar visual"},
      {"Leave without saving the changes to the avatar?",
       "Sair sem salvar as mudanças no avatar?"},
      {"A new avatar replaces this one, with its body type, clothes and colours. Nothing is saved "
       "until you choose \"Save and exit\". Go on?",
       "Um avatar novo substitui este, com tipo de corpo, roupas e cores. Nada é salvo até você "
       "escolher \"Salvar e sair\". Continuar?"},
      {"The avatar is wearing too many things to add this. Take something off first.",
       "O avatar está usando coisas demais para pôr isto. Tire alguma coisa antes."},
      {"This avatar's body isn't one of the stock ones. Choose a new avatar to edit it.",
       "O corpo deste avatar não é um dos padrões. Escolha um avatar novo para editar."},
      {"This outfit is already saved.", "Este visual já está salvo."},
      {"Outfits storage is full. Delete an outfit to save this one.",
       "Não cabem mais visuais. Apague um para salvar este."},
      {"Enter a name for your outfit.", "Digite um nome para o seu visual."},
      {"Could not save the outfit.", "Não foi possível salvar o visual."},
      {"Could not delete the outfit.", "Não foi possível apagar o visual."},
      {"Do you want to wear this outfit, or delete it?",
       "Você quer vestir este visual ou apagá-lo?"},
      {"Are you sure you want to delete this outfit?", "Tem certeza de que quer apagar este visual?"},
      {"Could not save the avatar.", "Não foi possível salvar o avatar."},
      {"The avatar can't be shown.", "Não deu para mostrar o avatar."},
      {"No AvatarAssetPack.toc was found, so there are no parts to choose from. See the README "
       "(tools/prepare_avatar.py).",
       "O AvatarAssetPack.toc não foi encontrado, então não há peças para escolher. Veja o README "
       "(tools/prepare_avatar.py)."},
  };
  auto found = kPt.find(en);
  return found == kPt.end() ? en : found->second;
}

std::string Format(const char* format, int a, int b) {
  char buffer[128];
  std::snprintf(buffer, sizeof(buffer), format, a, b);
  return buffer;
}

// --- Colours -------------------------------------------------------------------

constexpr ImU32 Rgba(int r, int g, int b, int a = 255) {
  return IM_COL32(r, g, b, a);
}
using dcc::ui::kBackBottom;
using dcc::ui::kBackTop;
using dcc::ui::kText;
using dcc::ui::kTextDim;
using dcc::ui::kTextOnFocus;
using dcc::ui::kTile;
using dcc::ui::kTileFocus;
using dcc::ui::RadialGradient;

ImU32 ToImColor(uint32_t argb) {
  return Rgba((argb >> 16) & 0xFF, (argb >> 8) & 0xFF, argb & 0xFF);
}

// Hue (0-360), saturation and value (0-1), for a colour of one's own.
std::array<double, 3> ToHsv(uint32_t argb) {
  const double r = ((argb >> 16) & 0xFF) / 255.0;
  const double g = ((argb >> 8) & 0xFF) / 255.0;
  const double b = (argb & 0xFF) / 255.0;
  const double hi = std::max({r, g, b}), lo = std::min({r, g, b});
  const double d = hi - lo;
  double h = 0;
  if (d > 0) {
    if (hi == r) {
      h = 60 * std::fmod((g - b) / d + 6, 6.0);
    } else if (hi == g) {
      h = 60 * ((b - r) / d + 2);
    } else {
      h = 60 * ((r - g) / d + 4);
    }
  }
  return {h, hi > 0 ? d / hi : 0.0, hi};
}

uint32_t FromHsv(const std::array<double, 3>& hsv) {
  const double h = std::fmod(hsv[0], 360.0), s = hsv[1], v = hsv[2];
  const double c = v * s;
  const double x = c * (1 - std::fabs(std::fmod(h / 60.0, 2.0) - 1));
  const double m = v - c;
  double rgb[3];
  switch (int(h / 60) % 6) {
    case 0: rgb[0] = c, rgb[1] = x, rgb[2] = 0; break;
    case 1: rgb[0] = x, rgb[1] = c, rgb[2] = 0; break;
    case 2: rgb[0] = 0, rgb[1] = c, rgb[2] = x; break;
    case 3: rgb[0] = 0, rgb[1] = x, rgb[2] = c; break;
    case 4: rgb[0] = x, rgb[1] = 0, rgb[2] = c; break;
    default: rgb[0] = c, rgb[1] = 0, rgb[2] = x; break;
  }
  uint32_t out = 0xFF000000u;
  for (int i = 0; i < 3; ++i) {
    out |= uint32_t(std::lround((rgb[i] + m) * 255.0)) << (16 - 8 * i);
  }
  return out;
}

// Colours to choose from: a few hand picked anchors blended in even steps.
// "Another colour" picks any.
std::vector<uint32_t> Blend(std::initializer_list<uint32_t> anchors, int per_span) {
  std::vector<uint32_t> a(anchors);
  std::vector<uint32_t> out;
  for (size_t i = 0; i + 1 < a.size(); ++i) {
    for (int s = 0; s < per_span; ++s) {
      const double t = double(s) / per_span;
      uint32_t rgb = 0xFF000000u;
      for (int shift : {16, 8, 0}) {
        const double x = ((a[i] >> shift) & 0xFF) * (1 - t) + ((a[i + 1] >> shift) & 0xFF) * t;
        rgb |= uint32_t(std::lround(x)) << shift;
      }
      out.push_back(rgb);
    }
  }
  out.push_back(0xFF000000u | a.back());
  return out;
}

std::vector<uint32_t> Palette(uint32_t which) {
  switch (which) {
    case editing::kSkinColor:
      return Blend({0xFCE6D6, 0xF0C8A8, 0xD9A07A, 0xB57650, 0x8A5232, 0x5E351E, 0x3A2014}, 3);
    case editing::kHairColor:
    case editing::kEyebrowColor:
    case editing::kFacialHairColor:
      return Blend({0x0E0E0E, 0x3B2418, 0x6A4228, 0x9C6B3E, 0xD7B271, 0xF0DFA8, 0xB4472A,
                    0x7F7F7F, 0xE8E8E8, 0x2F57C9, 0x2E9E6A, 0xC03A8C},
                   2);
    case editing::kEyeColor:
      return Blend({0x24140A, 0x5E3A1C, 0x8A6A2E, 0x5C8A3A, 0x2F7A8E, 0x4C78B8, 0x8C9FB0,
                    0x6E4E9E},
                   3);
    case editing::kLipColor:
      return Blend({0xF0B2A6, 0xD27A70, 0xB04A4E, 0x7E2A36, 0x4C1C26, 0xE0569A, 0x8E4FB0}, 3);
    case editing::kEyeShadowColor:
      return Blend({0xE6C8B8, 0xB98F9E, 0x8A6AA8, 0x4E6CB0, 0x3E8A7A, 0x6E8E3E, 0xC08A3A,
                    0x2A2A2A},
                   3);
    default:
      return Blend({0xF4DCCC, 0xC89478, 0x8A5A44, 0x4A3028, 0x9E3E4E, 0x3E5E9E}, 3);
  }
}

// Whether the editor lists the entry for an avatar of |body|: it fits that
// body and is styled for it, for both, or for anyone.
bool ForBody(const avatar::CatalogEntry& entry, uint32_t body) {
  return (entry.listing & 1) && !(entry.listing & 2) && (entry.body_type & body) &&
         (!entry.style || (entry.style & body));
}

struct Camera {
  double zoom = 1.0, focus = 0.5, yaw = 0.3;
};
// Where each kind of screen looks.
Camera CameraFor(Kind kind) {
  switch (kind) {
    case Kind::kEyes:
    case Kind::kEyebrows:
    case Kind::kEyeShadow:
      return {4.2, 0.93, 0.0};
    case Kind::kMouth:
      return {4.2, 0.89, 0.0};
    case Kind::kNose:
      return {4.2, 0.91, 1.2};
    case Kind::kChin:
      return {3.6, 0.89, 0.4};
    case Kind::kEars:
      return {3.6, 0.92, 1.4};
    case Kind::kFacialHair:
    case Kind::kFacialMarks:
      return {3.6, 0.9, 0.3};
    case Kind::kHair:
    case Kind::kHeadwear:
      return {2.8, 0.9, 0.5};
    case Kind::kGlasses:
      return {3.8, 0.92, 0.3};
    case Kind::kEarrings:
      return {3.8, 0.91, 1.2};
    case Kind::kTop:
      return {1.7, 0.66, 0.3};
    case Kind::kBottom:
      return {1.7, 0.32, 0.3};
    case Kind::kShoes:
      return {3.0, 0.06, 0.6};
    case Kind::kGloves:
    case Kind::kWristwear:
    case Kind::kRing:
      return {2.6, 0.48, 0.9};
    default:
      return {};
  }
}

enum class ScreenType {
  kMenu,
  kItems,
  kColours,
  kBodySize,
  kVariants,
  kNewAvatar,
  kCustomColour,  // hue, saturation and brightness of a colour of one's own
  kOutfits,       // the outfits saved, and saving the one worn
};
enum class EntryType {
  kOpen,  // opens another screen
  kSave,  // saves and leaves
  kNew,   // asks, then opens the new avatars
  kItem,  // a part
  kNone,  // nothing of the kind
  kColour,
  kOtherColour,
  kNoShadow,
  kVariant,  // a set of colours of the worn part
  kCandidate,
  kSaveOutfit,  // saves what the avatar wears as an outfit
  kOutfit,      // a saved outfit (candidate: its manifest)
};

// The index an awarded item has in place of a stock part's.
constexpr uint16_t kAwardIndex = 0xFFFF;

struct Entry {
  EntryType type = EntryType::kOpen;
  std::string label;
  std::function<void()> open;  // kOpen
  uint16_t index = 0;          // kItem: the stock part's, or kAwardIndex
  uint32_t mask = 0;
  std::array<uint8_t, 16> id = {};
  uint32_t colour = 0;  // kColour
  std::array<uint32_t, 3> variant = {};
  Manifest candidate;
};

struct Screen {
  ScreenType type = ScreenType::kMenu;
  std::string title;
  Kind kind = Kind::kNone;
  int colour = -1;  // the colour index of a colour screen
  Camera camera;
  std::vector<Entry> entries;
  int focus = 0;
  int cols = 1, rows = 8;
  // Whether the avatar tries the focused entry on; not until the user moves
  // when nothing on the screen matched what it wears.
  bool try_on = true;
  std::array<double, 3> hsv = {};  // kCustomColour
};

// --- Saved outfits: avatar/outfits/NNN.bin, the manifest then the name -----------

struct Outfit {
  std::string name;
  Manifest manifest;
  std::filesystem::path path;
};

std::filesystem::path OutfitDir() {
  return dcc::ActiveOutfitDir();
}

std::vector<Outfit> ListOutfits() {
  std::vector<Outfit> out;
  std::error_code ec;
  if (!std::filesystem::is_directory(OutfitDir(), ec)) {
    return out;
  }
  std::vector<std::filesystem::path> files;
  for (const auto& item : std::filesystem::directory_iterator(OutfitDir(), ec)) {
    if (item.path().extension() == ".bin") {
      files.push_back(item.path());
    }
  }
  std::sort(files.begin(), files.end());
  for (const auto& path : files) {
    std::ifstream in(path, std::ios::binary);
    std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                               std::istreambuf_iterator<char>());
    if (bytes.size() < editing::kManifestSize) {
      continue;
    }
    Outfit outfit;
    outfit.manifest.assign(bytes.begin(), bytes.begin() + editing::kManifestSize);
    outfit.name.assign(bytes.begin() + editing::kManifestSize, bytes.end());
    outfit.path = path;
    out.push_back(std::move(outfit));
  }
  return out;
}

bool SaveOutfitFile(const std::string& name, const Manifest& manifest) {
  std::error_code ec;
  std::filesystem::create_directories(OutfitDir(), ec);
  for (int i = 1; i < 1000; ++i) {
    char file[16];
    std::snprintf(file, sizeof(file), "%03d.bin", i);
    const auto path = OutfitDir() / file;
    if (std::filesystem::exists(path, ec)) {
      continue;
    }
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(manifest.data()), manifest.size());
    out.write(name.data(), std::streamsize(name.size()));
    return bool(out);
  }
  return false;
}

// --- Building and drawing avatars off the UI thread ----------------------------

// Builds avatars (BuildHostAvatar through guest memory, then the CPU model)
// and keeps the last few; renders the thumbnails of a page. The preview the
// screen asks for goes before any thumbnail.
class Builder {
 public:
  struct Thumb {
    uint64_t generation = 0;
    int index = 0;
    AvatarImage image;
  };

  Builder() : thread_([this] { Run(); }) {}
  ~Builder() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
  }

  // The model of |manifest| when it has been built; otherwise asks for it.
  ModelPtr Model(const Manifest& manifest) {
    std::lock_guard lock(mutex_);
    for (auto it = cache_.begin(); it != cache_.end(); ++it) {
      if (it->first == manifest) {
        cache_.splice(cache_.begin(), cache_, it);
        return it->second;
      }
    }
    if (std::find(failed_.begin(), failed_.end(), manifest) != failed_.end()) {
      return nullptr;
    }
    if (wanted_ != manifest) {
      wanted_ = manifest;
      wake_.notify_all();
    }
    return nullptr;
  }
  bool Failed(const Manifest& manifest) {
    std::lock_guard lock(mutex_);
    return std::find(failed_.begin(), failed_.end(), manifest) != failed_.end();
  }

  // Thumbnails of a page: earlier requests of another generation are dropped.
  void RequestThumb(uint64_t generation, int index, Manifest manifest, int width, int height,
                    Camera camera) {
    std::lock_guard lock(mutex_);
    if (generation != thumb_generation_) {
      thumb_generation_ = generation;
      thumb_jobs_.clear();
    }
    thumb_jobs_.push_back({generation, index, std::move(manifest), width, height, camera});
    wake_.notify_all();
  }
  void CancelThumbs(uint64_t generation) {
    std::lock_guard lock(mutex_);
    thumb_generation_ = generation;
    thumb_jobs_.clear();
  }
  std::vector<Thumb> TakeThumbs() {
    std::lock_guard lock(mutex_);
    return std::exchange(thumbs_done_, {});
  }

 private:
  struct ThumbJob {
    uint64_t generation;
    int index;
    Manifest manifest;
    int width, height;
    Camera camera;
  };

  ModelPtr Build(const Manifest& manifest) {
    {
      std::lock_guard lock(mutex_);
      for (const auto& [m, model] : cache_) {
        if (m == manifest) {
          return model;
        }
      }
    }
    avatar::HostAvatar host;
    ModelPtr model;
    if (manifest.size() == editing::kManifestSize &&
        avatar::BuildHostAvatar(manifest.data(), &host)) {
      model = xe::ui::PrepareConsoleAvatar(host);
    }
    std::lock_guard lock(mutex_);
    if (!model) {
      failed_.push_back(manifest);
      if (failed_.size() > 16) {
        failed_.erase(failed_.begin());
      }
      return nullptr;
    }
    cache_.emplace_front(manifest, model);
    while (cache_.size() > 24) {
      cache_.pop_back();
    }
    return model;
  }

  void Run() {
    std::unique_lock lock(mutex_);
    while (!stop_) {
      if (!wanted_.empty()) {
        Manifest manifest = std::exchange(wanted_, {});
        lock.unlock();
        Build(manifest);
        lock.lock();
        continue;
      }
      if (!thumb_jobs_.empty()) {
        ThumbJob job = std::move(thumb_jobs_.front());
        thumb_jobs_.pop_front();
        lock.unlock();
        Thumb thumb{job.generation, job.index, {}};
        if (ModelPtr model = Build(job.manifest)) {
          ConsoleAvatarCamera camera;
          camera.zoom = job.camera.zoom;
          camera.focus = job.camera.focus;
          thumb.image = xe::ui::RenderConsoleAvatar(*model, job.width, job.height, 0.0,
                                                    job.camera.yaw, 0.0, camera, nullptr,
                                                    nullptr);
        }
        lock.lock();
        if (thumb.generation == thumb_generation_) {
          thumbs_done_.push_back(std::move(thumb));
        }
        continue;
      }
      wake_.wait(lock);
    }
  }

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  Manifest wanted_;
  std::list<std::pair<Manifest, ModelPtr>> cache_;
  std::vector<Manifest> failed_;
  uint64_t thumb_generation_ = 0;
  std::deque<ThumbJob> thumb_jobs_;
  std::vector<Thumb> thumbs_done_;
  std::thread thread_;
};

// Renders the big avatar, one frame at a time: the UI posts what to draw and
// takes the last frame done.
class Renderer {
 public:
  struct Frame {
    AvatarImage image;
    double ground = 0, scale = 1;
  };
  Renderer() : thread_([this] { Run(); }) {}
  ~Renderer() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
  }
  void Post(ModelPtr model, int width, int height, double time, double yaw,
            ConsoleAvatarCamera camera) {
    std::lock_guard lock(mutex_);
    job_ = Job{std::move(model), width, height, time, yaw, camera};
    wake_.notify_all();
  }
  std::optional<Frame> Take() {
    std::lock_guard lock(mutex_);
    return std::exchange(done_, std::nullopt);
  }

 private:
  struct Job {
    ModelPtr model;
    int width, height;
    double time, yaw;
    ConsoleAvatarCamera camera;
  };
  void Run() {
    std::unique_lock lock(mutex_);
    while (!stop_) {
      if (!job_) {
        wake_.wait(lock);
        continue;
      }
      Job job = std::move(*job_);
      job_.reset();
      lock.unlock();
      Frame frame;
      if (job.model) {
        frame.image = xe::ui::RenderConsoleAvatar(*job.model, job.width, job.height, job.time,
                                                  job.yaw, 0.0, job.camera, &frame.ground,
                                                  &frame.scale);
      }
      lock.lock();
      done_ = std::move(frame);
    }
  }
  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  std::optional<Job> job_;
  std::optional<Frame> done_;
  std::thread thread_;
};

using dcc::ui::Texture;

// The picture of a profile's avatar in the profile picker.
void SaveProfilePicture(const ConsoleAvatarModel& model, const std::filesystem::path& dir) {
  ConsoleAvatarCamera camera;
  AvatarImage image =
      xe::ui::RenderConsoleAvatar(model, 192, 256, 0.0, 0.35, 0.0, camera, nullptr, nullptr);
  dcc::ProfilePicture picture{image.width, image.height, std::move(image.rgba)};
  if (!dcc::SavePicture(dir, picture)) {
    REXLOG_WARN("Avatar editor: the picture of the profile could not be saved in '{}'",
                dir.string());
  }
}

void SetImage(Texture& texture, const AvatarImage& image) {
  if (image.rgba.size() >= size_t(image.width) * image.height * 4) {
    texture.Set(image.width, image.height, image.rgba.data());
  }
}

// --- The editor ----------------------------------------------------------------

constexpr int kThumbSlots = 8;
constexpr int16_t kStickDeadZone = 16000;
constexpr uint16_t kPadUp = rex::hid::kPadDPadUp;
constexpr uint16_t kPadDown = rex::hid::kPadDPadDown;
constexpr uint16_t kPadLeft = rex::hid::kPadDPadLeft;
constexpr uint16_t kPadRight = rex::hid::kPadDPadRight;

using Fonts = dcc::ui::Fonts;

class AvatarEditor final : public rex::ui::DialogBase {
 public:
  AvatarEditor(rex::hid::IInputSystem& input, rex::kernel::TitleRuntime& title, Fonts fonts)
      : input_(input), title_(title), fonts_(fonts) {}

  bool NeedsContinuousPaint() const override { return true; }
  bool WantsExclusiveInput() const override { return false; }

  void OnShow() override {
    // Opened again after F6 hid it: carry on where it was (a new session
    // starts in Draw, where the ImGui context is current).
    pad_buttons_ = 0xFFFF;
    nav_held_ = 0;
  }

  bool Draw(ImGuiIO& io) override {
    last_draw.store(Seconds());
    if (close_) {
      close_ = false;
      Reset();
      return false;
    }
    if (stack_.empty()) {
      Start();
    }
    Tick(io);
    Paint(io);
    return true;
  }

 private:
  // --- Starting and leaving -------------------------------------------------------

  void Start() {
    const uint32_t language = uint32_t(title_.GetUserLanguage());
    portuguese = dcc::ui::UsePortuguese(language);
    builder_ = std::make_unique<Builder>();
    renderer_ = std::make_unique<Renderer>();
    main_texture_ = std::make_unique<Texture>();
    for (auto& slot : thumb_textures_) {
      slot = std::make_unique<Texture>();
    }
    manifest_.assign(editing::kManifestSize, 0);
    if (!dcc::GetUserManifest(0, manifest_.data())) {
      manifest_.assign(editing::kManifestSize, 0);
    }
    catalog_ = avatar::AssetCatalog(language >= 1 && language < 13 ? language : 1);
    awards_ = dcc::avatar_awards::Owned();
    PrepareManifest(manifest_.data());
    original_ = manifest_;
    preview_ = manifest_;
    undo_.clear();
    pad_buttons_ = 0xFFFF;
    nav_held_ = 0;
    yaw_ = 0.3;
    camera_ = {};
    PushMain();
    if (catalog_.empty()) {
      Notice(T("No AvatarAssetPack.toc was found, so there are no parts to choose from. See the "
               "README (tools/prepare_avatar.py)."));
    }
  }

  void Reset() {
    stack_.clear();
    modal_.reset();
    renderer_.reset();
    builder_.reset();
    main_texture_.reset();
    for (auto& slot : thumb_textures_) {
      slot.reset();
    }
    shown_model_.reset();
  }

  void Finish() { close_ = true; }

  void SaveAndExit() {
    std::string error;
    if (!dcc::SaveUserManifest(0, manifest_.data(), &error)) {
      REXLOG_ERROR("Avatar editor: {}", error);
      Notice(std::string(T("Could not save the avatar.")) + "\n" + error);
      return;
    }
    original_ = manifest_;
    // The profile picker shows this picture of the avatar.
    if (const dcc::Profile* profile = dcc::ActiveProfile()) {
      if (ModelPtr model = builder_ ? builder_->Model(manifest_) : nullptr) {
        SaveProfilePicture(*model, profile->dir);
      }
    }
    Finish();
  }

  void LeaveWithoutSaving() {
    if (manifest_ == original_) {
      Finish();
      return;
    }
    Ask(T("Leave without saving the changes to the avatar?"), [this](bool yes) {
      if (yes) {
        Finish();
      }
    });
  }

  // --- Messages over the editor ------------------------------------------------------

  struct Modal {
    std::string text;
    std::vector<std::string> buttons;
    int focus = 0;
    int cancel = -1;  // the answer B gives; -1 when B does nothing
    bool text_input = false;
    std::array<char, 64> value = {};
    bool first_frame = true;
    std::function<void(int, const std::string&)> done;
  };

  void Notice(std::string text, std::function<void(int)> done = nullptr) {
    Modal modal;
    modal.text = std::move(text);
    modal.buttons = {T("OK")};
    modal.cancel = 0;
    modal.done = [done](int answer, const std::string&) {
      if (done) {
        done(answer);
      }
    };
    modal_ = std::move(modal);
  }
  void Ask(std::string text, std::function<void(bool)> done) {
    Modal modal;
    modal.text = std::move(text);
    modal.buttons = {T("Yes"), T("No")};
    modal.focus = 1;
    modal.cancel = 1;
    modal.done = [done](int answer, const std::string&) { done(answer == 0); };
    modal_ = std::move(modal);
  }

  void Answer(int answer) {
    Modal modal = std::move(*modal_);
    modal_.reset();
    // The press that answered isn't a press on the editor.
    pad_buttons_ = 0xFFFF;
    nav_held_ = 0;
    if (modal.done) {
      modal.done(answer, std::string(modal.value.data()));
    }
  }

  // --- The screens --------------------------------------------------------------------

  Screen& Top() { return stack_.back(); }
  const Screen& Top() const { return stack_.back(); }
  uint32_t BodyType() const { return avatar::ManifestBodyType(manifest_.data()); }
  bool Editable() const { return BodyType() != 0; }

  bool HasItems(Kind kind) const {
    const uint32_t body = BodyType();
    const Kind listed = kind == Kind::kEyeShadow ? Kind::kEyes : kind;
    return std::any_of(catalog_.begin(), catalog_.end(),
                       [&](const avatar::CatalogEntry& entry) {
                         return ForBody(entry, body) && editing::KindOf(entry.mask) == listed;
                       }) ||
           !AwardsFor(kind).empty();
  }

  // The items the game awarded to the profile that are of |kind| and fit the avatar's body.
  std::vector<const dcc::avatar_awards::Award*> AwardsFor(Kind kind) const {
    std::vector<const dcc::avatar_awards::Award*> awards;
    for (const auto* award : awards_) {
      if (editing::KindOf(award->mask) == kind && (award->id[7] & BodyType())) {
        awards.push_back(award);
      }
    }
    return awards;
  }

  void Push(Screen screen) {
    screen.focus = std::clamp(screen.focus, 0, std::max(0, int(screen.entries.size()) - 1));
    stack_.push_back(std::move(screen));
    user_zoom_ = 1.0;
    user_yaw_ = 0.0;
    ClearThumbs();
    UpdatePreview();
  }

  Entry OpenEntry(const std::string& label, std::function<void()> open) {
    Entry e;
    e.type = EntryType::kOpen;
    e.label = label;
    e.open = std::move(open);
    return e;
  }

  // A menu; entries that lead nowhere are left out, and a menu of one entry
  // opens that entry instead.
  void PushMenu(const std::string& title, std::vector<Entry> entries) {
    std::erase_if(entries, [](const Entry& e) { return e.type == EntryType::kOpen && !e.open; });
    if (entries.empty()) {
      return;
    }
    if (entries.size() == 1 && entries[0].type == EntryType::kOpen) {
      entries[0].open();
      return;
    }
    Screen screen;
    screen.type = ScreenType::kMenu;
    screen.title = title;
    screen.entries = std::move(entries);
    Push(std::move(screen));
  }

  Entry ItemsEntry(const std::string& label, Kind kind) {
    if (!HasItems(kind)) {
      return OpenEntry(label, nullptr);
    }
    return OpenEntry(label, [this, label, kind]() { PushItems(label, kind); });
  }
  Entry ColourEntry(const std::string& label, uint32_t index, Kind needs) {
    if (needs != Kind::kNone && !HasItems(needs)) {
      return OpenEntry(label, nullptr);
    }
    return OpenEntry(label, [this, label, index, needs]() { PushColours(label, index, needs); });
  }

  void PushMain() {
    std::vector<Entry> entries;
    entries.push_back(OpenEntry(T("My features"), [this]() { PushFeatures(); }));
    entries.push_back(OpenEntry(T("My style"), [this]() { PushStyle(); }));
    Entry fresh;
    fresh.type = EntryType::kNew;
    fresh.label = T("Choose a new avatar");
    entries.push_back(fresh);
    Entry save;
    save.type = EntryType::kSave;
    save.label = T("Save and exit");
    entries.push_back(save);
    Screen screen;
    screen.type = ScreenType::kMenu;
    screen.title = T("My avatar");
    screen.entries = std::move(entries);
    stack_.clear();
    Push(std::move(screen));
  }

  void PushFeatures() {
    if (!Editable()) {
      NotEditable();
      return;
    }
    PushMenu(T("My features"),
             {ItemsEntry(T("Hairstyle"), Kind::kHair),
              OpenEntry(T("Face"),
                        [this]() {
                          PushMenu(T("Face"), {ItemsEntry(T("Facial hair"), Kind::kFacialHair),
                                               ItemsEntry(T("Facial features"),
                                                          Kind::kFacialMarks)});
                        }),
              OpenEntry(T("Eyes and eyebrows"),
                        [this]() {
                          PushMenu(T("Eyes and eyebrows"),
                                   {ItemsEntry(T("Eyes"), Kind::kEyes),
                                    ItemsEntry(T("Eyebrows"), Kind::kEyebrows)});
                        }),
              OpenEntry(T("Mouth and chin"),
                        [this]() {
                          PushMenu(T("Mouth and chin"), {ItemsEntry(T("Mouth"), Kind::kMouth),
                                                         ItemsEntry(T("Chin"), Kind::kChin)});
                        }),
              ItemsEntry(T("Ears"), Kind::kEars), ItemsEntry(T("Nose"), Kind::kNose),
              OpenEntry(T("Body size"), [this]() { PushBodySize(); }),
              OpenEntry(T("Colours"), [this]() { PushColourMenu(); })});
  }

  void PushColourMenu() {
    PushMenu(T("Colours"),
             {ColourEntry(T("Skin"), editing::kSkinColor, Kind::kNone),
              ColourEntry(T("Hair"), editing::kHairColor, Kind::kHair),
              ColourEntry(T("Eyes"), editing::kEyeColor, Kind::kEyes),
              ColourEntry(T("Eyebrows"), editing::kEyebrowColor, Kind::kEyebrows),
              ColourEntry(T("Lips"), editing::kLipColor, Kind::kMouth),
              ColourEntry(T("Eye shadow"), editing::kEyeShadowColor, Kind::kEyeShadow),
              ColourEntry(T("Facial hair"), editing::kFacialHairColor, Kind::kFacialHair),
              ColourEntry(T("Facial features"), editing::kFacialMarkColor, Kind::kFacialMarks)});
  }

  void PushStyle() {
    if (!Editable()) {
      NotEditable();
      return;
    }
    PushMenu(T("My style"),
             {ItemsEntry(T("Headwear"), Kind::kHeadwear), ItemsEntry(T("Tops"), Kind::kTop),
              ItemsEntry(T("Bottoms"), Kind::kBottom), ItemsEntry(T("Shoes"), Kind::kShoes),
              OpenEntry(T("Accessories"),
                        [this]() {
                          PushMenu(T("Accessories"),
                                   {ItemsEntry(T("Glasses"), Kind::kGlasses),
                                    ItemsEntry(T("Wristwear"), Kind::kWristwear),
                                    ItemsEntry(T("Gloves"), Kind::kGloves),
                                    ItemsEntry(T("Rings"), Kind::kRing),
                                    ItemsEntry(T("Earrings"), Kind::kEarrings)});
                        }),
              ItemsEntry(T("Props"), Kind::kProp), ItemsEntry(T("Outfits"), Kind::kCostume),
              OpenEntry(T("My outfits"), [this]() { PushOutfits(); })});
  }

  void PushItems(const std::string& title, Kind kind) {
    Screen screen;
    screen.type = ScreenType::kItems;
    screen.title = title;
    screen.kind = kind;
    screen.camera = CameraFor(kind);
    screen.cols = 2;
    screen.rows = 4;
    // A "none" entry where the kind can be left out.
    const bool optional = kind == Kind::kFacialHair || kind == Kind::kFacialMarks ||
                          (editing::IsWearable(kind) && !editing::IsRequired(kind));
    if (optional) {
      Entry none;
      none.type = EntryType::kNone;
      none.label = T("None");
      screen.entries.push_back(none);
    }
    // The game's awards come first.
    for (const auto* award : AwardsFor(kind)) {
      Entry e;
      e.type = EntryType::kItem;
      e.index = kAwardIndex;
      e.mask = award->mask;
      e.id = award->id;
      e.label = award->name;
      screen.entries.push_back(std::move(e));
    }
    const uint32_t body = BodyType();
    for (const auto& item : catalog_) {
      if (!ForBody(item, body) || editing::KindOf(item.mask) != kind) {
        continue;
      }
      Entry e;
      e.type = EntryType::kItem;
      e.index = item.index;
      e.mask = item.mask;
      avatar::MakeStockId(e.id.data(), item.mask, item.index, item.body_type);
      e.label = item.name.empty() ? std::string(T("Item")) + " " + std::to_string(item.index)
                                  : item.name;
      screen.entries.push_back(std::move(e));
    }
    if (screen.entries.empty()) {
      return;
    }
    screen.try_on = false;
    for (size_t i = 0; i < screen.entries.size(); ++i) {
      if (IsWorn(screen, screen.entries[i])) {
        screen.focus = int(i);
        screen.try_on = true;
        break;
      }
    }
    Push(std::move(screen));
  }

  void PushColours(const std::string& title, uint32_t index, Kind kind) {
    Screen screen;
    screen.type = ScreenType::kColours;
    screen.title = title;
    screen.colour = int(index);
    screen.kind = kind;
    screen.camera = kind == Kind::kNone ? Camera{} : CameraFor(kind);
    screen.cols = 6;
    screen.rows = 5;
    if (index == editing::kEyeShadowColor) {
      Entry off;
      off.type = EntryType::kNoShadow;
      off.label = T("No eye shadow");
      screen.entries.push_back(off);
    }
    for (uint32_t colour : Palette(index)) {
      Entry e;
      e.type = EntryType::kColour;
      e.colour = colour;
      screen.entries.push_back(e);
    }
    Entry other;
    other.type = EntryType::kOtherColour;
    other.label = T("Another colour...");
    screen.entries.push_back(other);
    screen.focus = int(screen.entries.size()) - 1;
    screen.try_on = false;
    for (size_t i = 0; i < screen.entries.size(); ++i) {
      if (IsWorn(screen, screen.entries[i])) {
        screen.focus = int(i);
        screen.try_on = true;
        break;
      }
    }
    Push(std::move(screen));
  }

  void PushVariants(const Entry& item, const std::vector<std::array<uint32_t, 3>>& sets) {
    Screen screen;
    screen.type = ScreenType::kVariants;
    screen.title = item.label;
    screen.kind = Top().kind;
    screen.camera = Top().camera;
    screen.cols = 4;
    screen.rows = 4;
    for (const auto& set : sets) {
      Entry e;
      e.type = EntryType::kVariant;
      e.variant = set;
      screen.entries.push_back(e);
    }
    screen.try_on = false;
    for (size_t i = 0; i < screen.entries.size(); ++i) {
      if (IsWorn(screen, screen.entries[i])) {
        screen.focus = int(i);
        screen.try_on = true;
      }
    }
    Push(std::move(screen));
  }

  void PushBodySize() {
    Screen screen;
    screen.type = ScreenType::kBodySize;
    screen.title = T("Body size");
    screen.camera = Camera{1.0, 0.5, 0.4};
    Entry height;
    height.type = EntryType::kOpen;
    height.label = T("Height");
    Entry weight = height;
    weight.label = T("Weight");
    screen.entries = {height, weight};
    Push(std::move(screen));
  }

  // What an outfit is: the worn parts and the defaults that come back under
  // them (+0x160 to +0x380 of the manifest).
  static constexpr uint32_t kOutfitStart = 0x160;
  static constexpr uint32_t kOutfitEnd = 0x380;
  static bool SameOutfit(const Manifest& a, const Manifest& b) {
    return a.size() >= kOutfitEnd && b.size() >= kOutfitEnd &&
           std::equal(a.begin() + kOutfitStart, a.begin() + kOutfitEnd, b.begin() + kOutfitStart);
  }

  void PushOutfits(int focus = -1) {
    saved_outfits_ = ListOutfits();
    Screen screen;
    screen.type = ScreenType::kOutfits;
    screen.title = T("My outfits");
    screen.camera = Camera{1.0, 0.5, 0.3};
    screen.cols = 2;
    screen.rows = 4;
    Entry save;
    save.type = EntryType::kSaveOutfit;
    save.label = T("Save this outfit");
    screen.entries.push_back(save);
    for (size_t i = 0; i < saved_outfits_.size(); ++i) {
      const auto& outfit = saved_outfits_[i];
      if (avatar::ManifestBodyType(outfit.manifest.data()) != BodyType()) {
        continue;
      }
      Entry e;
      e.type = EntryType::kOutfit;
      e.label = outfit.name;
      e.index = uint16_t(i);
      e.candidate = outfit.manifest;
      screen.entries.push_back(std::move(e));
    }
    screen.try_on = false;
    if (focus >= 0) {
      screen.focus = focus;
    }
    Push(std::move(screen));
  }

  // "Outfit" and one past the largest number the outfits' names end in.
  std::string NextOutfitName() const {
    unsigned largest = 0;
    for (const auto& outfit : saved_outfits_) {
      const std::string& name = outfit.name;
      size_t begin = name.size();
      while (begin > 0 && std::isdigit(static_cast<unsigned char>(name[begin - 1]))) {
        --begin;
      }
      if (begin < name.size() && name.size() - begin <= 4) {
        largest = std::max(largest, unsigned(std::stoul(name.substr(begin))));
      }
    }
    return std::string(T("Outfit")) + " " + std::to_string(largest + 1);
  }

  void SaveOutfit() {
    for (const auto& outfit : saved_outfits_) {
      if (SameOutfit(outfit.manifest, manifest_)) {
        Notice(T("This outfit is already saved."));
        return;
      }
    }
    if (saved_outfits_.size() >= 99) {
      Notice(T("Outfits storage is full. Delete an outfit to save this one."));
      return;
    }
    Modal modal;
    modal.text = T("Enter a name for your outfit.");
    modal.buttons = {T("Save"), T("Cancel")};
    modal.cancel = 1;
    modal.text_input = true;
    const std::string name = NextOutfitName();
    std::snprintf(modal.value.data(), modal.value.size(), "%s", name.c_str());
    modal.done = [this](int answer, const std::string& value) {
      if (answer != 0) {
        return;
      }
      std::string name = value;
      while (!name.empty() && name.back() == ' ') {
        name.pop_back();
      }
      if (name.empty()) {
        name = NextOutfitName();
      }
      if (!SaveOutfitFile(name, manifest_)) {
        Notice(T("Could not save the outfit."));
        return;
      }
      stack_.pop_back();
      PushOutfits(1);
    };
    modal_ = std::move(modal);
  }

  // Wear the outfit, or delete it.
  void ChooseOutfit(const Entry& e) {
    Modal modal;
    modal.text = T("Do you want to wear this outfit, or delete it?");
    modal.buttons = {T("Wear"), T("Delete outfit"), T("Cancel")};
    modal.cancel = 2;
    modal.done = [this, e](int answer, const std::string&) {
      if (answer == 0) {
        if (auto next = Applied(Top(), e)) {
          Commit(std::move(*next));
          UpdatePreview();
        }
      } else if (answer == 1) {
        Ask(T("Are you sure you want to delete this outfit?"), [this, e](bool yes) {
          if (!yes || e.index >= saved_outfits_.size()) {
            return;
          }
          std::error_code ec;
          if (!std::filesystem::remove(saved_outfits_[e.index].path, ec)) {
            Notice(T("Could not delete the outfit."));
            return;
          }
          const int focus = Top().focus;
          stack_.pop_back();
          PushOutfits(focus);
        });
      }
    };
    modal_ = std::move(modal);
  }

  // A colour of one's own for the colour screen under it.
  void PushCustomColour() {
    const Screen& under = Top();
    Screen screen;
    screen.type = ScreenType::kCustomColour;
    screen.title = T("Your own colour");
    screen.colour = under.colour;
    screen.kind = under.kind;
    screen.camera = under.camera;
    screen.hsv = ToHsv(editing::GetColor(manifest_.data(), uint32_t(under.colour)));
    for (const char* label : {T("Hue"), T("Saturation"), T("Brightness")}) {
      Entry row;
      row.type = EntryType::kOpen;
      row.label = label;
      screen.entries.push_back(row);
    }
    Push(std::move(screen));
  }
  Entry CustomColourEntry(const Screen& screen) const {
    Entry e;
    e.type = EntryType::kColour;
    e.colour = FromHsv(screen.hsv);
    return e;
  }
  void StepCustom(int dir) {
    Screen& screen = Top();
    if (screen.focus == 0) {
      screen.hsv[0] = std::fmod(screen.hsv[0] + dir * 10.0 + 360.0, 360.0);
    } else {
      double& value = screen.hsv[screen.focus];
      value = std::clamp(std::round(value * 20.0 + dir) / 20.0, 0.0, 1.0);
    }
    UpdatePreview();
  }
  bool IsStepScreen() const {
    return !stack_.empty() &&
           (Top().type == ScreenType::kBodySize || Top().type == ScreenType::kCustomColour);
  }
  void StepRow(int dir) {
    if (Top().type == ScreenType::kCustomColour) {
      StepCustom(dir);
    } else {
      StepBody(dir);
    }
  }

  // New avatars of both bodies, without accessories; the last page rolls more.
  void MoreCandidates() {
    Screen& screen = Top();
    constexpr int kPerRoll = 6;
    constexpr size_t kMost = 60;
    if (screen.entries.size() >= kMost) {
      return;
    }
    for (int i = 0; i < kPerRoll; ++i) {
      const uint32_t body = ((i + i / 3) % 2) ? 2 : 1;
      Manifest candidate(editing::kManifestSize);
      if (!avatar::RandomManifests(candidate.data(), 1, body)) {
        return;
      }
      PrepareManifest(candidate.data());
      editing::TakeOffAccessories(candidate.data());
      Entry e;
      e.type = EntryType::kCandidate;
      e.candidate = std::move(candidate);
      screen.entries.push_back(std::move(e));
    }
  }

  // --- What an entry does -------------------------------------------------------------

  bool IsWorn(const Screen& screen, const Entry& e) const {
    const uint8_t* m = manifest_.data();
    switch (e.type) {
      case EntryType::kColour:
        return editing::GetColor(m, uint32_t(screen.colour)) == e.colour &&
               (screen.colour != int(editing::kEyeShadowColor) || editing::HasEyeShadow(m));
      case EntryType::kNoShadow:
        return !editing::HasEyeShadow(m);
      case EntryType::kOutfit:
        return SameOutfit(manifest_, e.candidate);
      case EntryType::kVariant: {
        const int part = editing::WornPart(m, screen.kind);
        return part >= 0 && editing::PartColors(m, part) == e.variant;
      }
      case EntryType::kItem:
      case EntryType::kNone:
        break;
      default:
        return false;
    }
    const Kind kind = screen.kind;
    const uint8_t* worn = nullptr;
    if (editing::IsShape(kind)) {
      worn = editing::ShapeId(m, editing::ShapeSlot(kind));
    } else if (editing::IsFaceTexture(kind)) {
      worn = editing::FaceTextureId(m, editing::FaceTextureSlot(kind));
    } else if (editing::IsWearable(kind)) {
      const int part = editing::WornPart(m, kind);
      if (part < 0) {
        // Something of another kind may cover it (an outfit with a hat).
        return e.type == EntryType::kNone &&
               editing::PartCovering(m, editing::OwnComponent(kind)) < 0;
      }
      worn = editing::PartRecord(m, part);
    }
    if (e.type == EntryType::kNone) {
      return !worn || manifest_rules::IsNullId(worn);
    }
    if (worn && kind == Kind::kHair) {
      // Worn as its "(Hat)" cut under headwear.
      for (const auto& entry : catalog_) {
        if (entry.index == e.index && !manifest_rules::IsNullId(entry.link_id.data()) &&
            editing::SameId(worn, entry.link_id.data())) {
          return true;
        }
      }
    }
    return worn && editing::SameId(worn, e.id.data());
  }

  const uint8_t* EyeShadowFor(const uint8_t* manifest) const {
    const uint8_t* eyes = editing::FaceTextureId(manifest, editing::kEyesSlot);
    for (const auto& entry : catalog_) {
      if (editing::KindOf(entry.mask) != Kind::kEyes) {
        continue;
      }
      std::array<uint8_t, 16> id;
      avatar::MakeStockId(id.data(), entry.mask, entry.index, entry.body_type);
      if (editing::SameId(id.data(), eyes)) {
        return manifest_rules::IsNullId(entry.link_id.data()) ? nullptr : entry.link_id.data();
      }
    }
    return nullptr;
  }

  // Under headwear the hair is its "(Hat)" cut, which each hair names at +0x9C
  // of its TOC entry; without headwear the full cut comes back.
  void FitHairToHeadwear(uint8_t* m) const {
    const int hair = editing::WornPart(m, Kind::kHair);
    if (hair < 0) {
      return;
    }
    bool hat = false;
    const uint32_t count = manifest_rules::CountParts(m);
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t mask = manifest_rules::Mask(editing::PartRecord(m, int(i)));
      if ((mask & 0x40) && !(mask & 0x4)) {
        hat = true;
      }
    }
    uint8_t* worn = editing::PartRecord(m, hair);
    std::array<uint8_t, 16> id;
    if (hat) {
      for (const auto& entry : catalog_) {
        avatar::MakeStockId(id.data(), entry.mask, entry.index, entry.body_type);
        if (editing::SameId(id.data(), worn)) {
          if (!manifest_rules::IsNullId(entry.link_id.data())) {
            std::memcpy(worn, entry.link_id.data(), 16);
          }
          return;
        }
      }
      return;
    }
    const uint8_t* full = nullptr;
    for (const auto& entry : catalog_) {
      if (manifest_rules::IsNullId(entry.link_id.data()) ||
          !editing::SameId(entry.link_id.data(), worn)) {
        continue;
      }
      avatar::MakeStockId(id.data(), entry.mask, entry.index, entry.body_type);
      for (uint32_t o = manifest_rules::kDefaultParts;
           o < manifest_rules::kDefaultParts + 4 * manifest_rules::kPartRecordSize;
           o += manifest_rules::kPartRecordSize) {
        if (editing::SameId(m + o, id.data())) {
          std::memcpy(worn, id.data(), 16);
          return;
        }
      }
      if (!full && (entry.listing & 1)) {
        std::memcpy(worn, id.data(), 16);
        full = worn;
      }
    }
  }

  // The working avatar with |e| applied; none when it can't be (no room).
  std::optional<Manifest> Applied(const Screen& screen, const Entry& e) const {
    Manifest next = manifest_;
    uint8_t* m = next.data();
    const Kind kind = screen.kind;
    switch (e.type) {
      case EntryType::kItem:
      case EntryType::kNone: {
        const uint8_t* id = e.type == EntryType::kNone ? nullptr : e.id.data();
        if (editing::IsShape(kind)) {
          editing::SetShape(m, editing::ShapeSlot(kind), id);
        } else if (editing::IsFaceTexture(kind)) {
          editing::SetFaceTexture(m, editing::FaceTextureSlot(kind), id);
          // New eyes take the eye shadow made for them, when it's on.
          if (kind == Kind::kEyes && editing::HasEyeShadow(m)) {
            editing::SetEyeShadow(m, EyeShadowFor(m));
          }
        } else if (!id) {
          editing::TakeOff(m, kind);
        } else {
          // The colours worn before when the part offers them too, else its
          // first set.
          const auto sets = avatar::PartColorChoicesOf(e.id.data());
          std::array<uint32_t, 3> colors = {0xFF000000, 0xFF000000, 0xFF000000};
          if (!sets.empty()) {
            colors = sets.front();
            const int old = editing::WornPart(m, kind);
            if (old >= 0) {
              const auto previous = editing::PartColors(m, old);
              if (std::find(sets.begin(), sets.end(), previous) != sets.end()) {
                colors = previous;
              }
            }
          }
          if (!editing::Wear(m, id, e.mask, colors)) {
            return std::nullopt;
          }
        }
        break;
      }
      case EntryType::kColour:
        editing::SetColor(m, uint32_t(screen.colour), e.colour);
        if (screen.colour == int(editing::kHairColor)) {
          editing::SetHairPartColor(m, e.colour);
        }
        // Picking a shade of eye shadow puts it on.
        if (screen.colour == int(editing::kEyeShadowColor) && !editing::HasEyeShadow(m)) {
          if (const uint8_t* shadow = EyeShadowFor(m)) {
            editing::SetEyeShadow(m, shadow);
          }
        }
        break;
      case EntryType::kNoShadow:
        editing::SetEyeShadow(m, nullptr);
        break;
      case EntryType::kVariant: {
        const int part = editing::WornPart(m, kind);
        if (part < 0) {
          return std::nullopt;
        }
        editing::SetPartColors(m, part, e.variant);
        break;
      }
      case EntryType::kCandidate:
        return e.candidate;
      case EntryType::kOutfit:
        if (e.candidate.size() < kOutfitEnd) {
          return std::nullopt;
        }
        std::copy(e.candidate.begin() + kOutfitStart, e.candidate.begin() + kOutfitEnd,
                  next.begin() + kOutfitStart);
        break;
      default:
        return std::nullopt;
    }
    FitHairToHeadwear(m);
    return next;
  }

  // The avatar shown: the working one, with what is focused tried on.
  void UpdatePreview() {
    Manifest next = manifest_;
    Screen& screen = Top();
    if (screen.type == ScreenType::kCustomColour) {
      if (auto applied = Applied(screen, CustomColourEntry(screen))) {
        next = std::move(*applied);
      }
    }
    if (!screen.entries.empty() && screen.try_on && screen.type != ScreenType::kCustomColour &&
        screen.type != ScreenType::kMenu && screen.type != ScreenType::kBodySize) {
      if (auto applied = Applied(screen, screen.entries[screen.focus])) {
        next = std::move(*applied);
      }
    }
    if (next != preview_) {
      preview_ = std::move(next);
      // Asked for after a short pause, so running through a page stays quick.
      rebuild_at_ = Seconds() + 0.12;
    }
  }

  void Commit(Manifest next) {
    if (next == manifest_) {
      return;
    }
    constexpr size_t kMaxUndo = 64;
    if (undo_.size() >= kMaxUndo) {
      undo_.erase(undo_.begin());
    }
    undo_.push_back(manifest_);
    manifest_ = std::move(next);
    // The thumbnails show the avatar trying each part on.
    ClearThumbs();
  }

  void Undo() {
    if (undo_.empty()) {
      return;
    }
    manifest_ = undo_.back();
    undo_.pop_back();
    preview_ = manifest_;
    rebuild_at_ = 0;
    // The screens were made for what was worn; start over from the menu.
    PushMain();
  }

  // --- Moving around ------------------------------------------------------------------

  int PageSize() const { return Top().cols * Top().rows; }

  void FocusEntry(int focus) {
    Screen& screen = Top();
    if (screen.entries.empty()) {
      return;
    }
    focus = std::clamp(focus, 0, int(screen.entries.size()) - 1);
    if (focus == screen.focus) {
      return;
    }
    const int old_page = screen.focus / PageSize();
    screen.focus = focus;
    screen.try_on = true;
    if (screen.focus / PageSize() != old_page) {
      ClearThumbs();
      // The last page of new avatars rolls more.
      if (screen.type == ScreenType::kNewAvatar &&
          screen.focus / PageSize() == (int(screen.entries.size()) - 1) / PageSize()) {
        MoreCandidates();
      }
    }
    UpdatePreview();
  }

  void Move(int dx, int dy) {
    Screen& screen = Top();
    if (IsStepScreen()) {
      if (dy) {
        FocusEntry(screen.focus + dy);
      } else if (dx) {
        StepRow(dx);
      }
      return;
    }
    const int cols = screen.cols;
    const int count = int(screen.entries.size());
    int focus = screen.focus + dx + dy * cols;
    // Down from a short last row lands on its last entry.
    if (dy > 0 && focus >= count && screen.focus / cols < (count - 1) / cols) {
      focus = count - 1;
    }
    if (focus < 0 || focus >= count) {
      return;
    }
    FocusEntry(focus);
  }

  void Page(int dir) {
    const int size = PageSize();
    const int pages = (int(Top().entries.size()) + size - 1) / size;
    const int page = Top().focus / size + dir;
    if (page < 0 || page >= pages) {
      return;
    }
    FocusEntry(page * size + Top().focus % size);
  }

  void StepBody(int dir) {
    const uint32_t offset = Top().focus == 0 ? editing::kHeight : editing::kWeight;
    const int step =
        std::clamp(editing::BodyStep(editing::BodyScale(manifest_.data(), offset)) + dir, 0, 4);
    Manifest next = manifest_;
    editing::SetBodyScale(next.data(), offset, editing::kBodySteps[step]);
    if (next != manifest_) {
      Commit(std::move(next));
      UpdatePreview();
    }
  }

  void Activate() {
    if (stack_.empty() || Top().entries.empty()) {
      return;
    }
    Screen& screen = Top();
    // A copy: what follows may push screens over this one.
    const Entry e = screen.entries[screen.focus];
    switch (e.type) {
      case EntryType::kOpen:
        if (screen.type == ScreenType::kCustomColour) {
          // Keep the colour made, back on the colours.
          if (auto next = Applied(screen, CustomColourEntry(screen))) {
            Commit(std::move(*next));
          }
          stack_.pop_back();
          ClearThumbs();
          UpdatePreview();
        } else if (screen.type != ScreenType::kBodySize && e.open) {
          e.open();
        }
        return;
      case EntryType::kSave:
        SaveAndExit();
        return;
      case EntryType::kNew:
        ChooseNewAvatar();
        return;
      case EntryType::kOtherColour:
        PushCustomColour();
        return;
      case EntryType::kSaveOutfit:
        SaveOutfit();
        return;
      case EntryType::kOutfit:
        ChooseOutfit(e);
        return;
      case EntryType::kCandidate:
        Commit(e.candidate);
        PushMain();
        return;
      default:
        break;
    }
    auto next = Applied(screen, e);
    if (!next) {
      Notice(T("The avatar is wearing too many things to add this. Take something off first."));
      return;
    }
    Commit(std::move(*next));
    UpdatePreview();
    // A part that comes in several colours: choose one.
    if (e.type == EntryType::kItem && editing::IsWearable(screen.kind)) {
      const auto sets = avatar::PartColorChoicesOf(e.id.data());
      if (sets.size() > 1) {
        PushVariants(e, sets);
      }
    }
  }

  void Back() {
    if (stack_.size() > 1) {
      stack_.pop_back();
      ClearThumbs();
      user_zoom_ = 1.0;
      user_yaw_ = 0.0;
      UpdatePreview();
      return;
    }
    LeaveWithoutSaving();
  }

  void ChooseNewAvatar() {
    Ask(T("A new avatar replaces this one, with its body type, clothes and colours. Nothing is "
          "saved until you choose \"Save and exit\". Go on?"),
        [this](bool yes) {
          if (!yes) {
            return;
          }
          Screen screen;
          screen.type = ScreenType::kNewAvatar;
          screen.title = T("Choose a new avatar");
          screen.cols = 3;
          screen.rows = 2;
          stack_.push_back(std::move(screen));
          MoreCandidates();
          MoreCandidates();
          if (Top().entries.empty()) {
            stack_.pop_back();
            return;
          }
          user_zoom_ = 1.0;
          user_yaw_ = 0.0;
          ClearThumbs();
          UpdatePreview();
        });
  }

  void NotEditable() {
    Notice(T("This avatar's body isn't one of the stock ones. Choose a new avatar to edit it."));
  }

  // Makes sure each required category (hair, top, bottom, shoes) has a
  // default part to come back when what covers it comes off.
  void PrepareManifest(uint8_t* manifest) const {
    editing::SeedDefaults(manifest);
    const uint32_t body = avatar::ManifestBodyType(manifest);
    if (!body) {
      return;
    }
    for (const Kind kind : {Kind::kHair, Kind::kTop, Kind::kBottom, Kind::kShoes}) {
      const uint32_t component = editing::OwnComponent(kind);
      if (!editing::LacksDefault(manifest, component)) {
        continue;
      }
      for (const auto& entry : catalog_) {
        if (ForBody(entry, body) && entry.mask == component) {
          std::array<uint8_t, 16> id;
          avatar::MakeStockId(id.data(), entry.mask, entry.index, entry.body_type);
          const auto sets = avatar::PartColorChoices(entry.index);
          editing::SetDefault(manifest, id.data(), component,
                              sets.empty() ? std::array<uint32_t, 3>{0xFF000000, 0xFF000000,
                                                                     0xFF000000}
                                           : sets.front());
          break;
        }
      }
    }
  }

  // --- Thumbnails ------------------------------------------------------------------

  bool HasThumbs() const {
    const ScreenType type = Top().type;
    return type == ScreenType::kItems || type == ScreenType::kOutfits ||
           type == ScreenType::kNewAvatar;
  }

  void ClearThumbs() {
    ++thumb_generation_;
    thumbs_requested_ = false;
    for (auto& slot : thumb_textures_) {
      if (slot) {
        slot->Clear();
      }
    }
    if (builder_) {
      builder_->CancelThumbs(thumb_generation_);
    }
  }

  void RequestThumbs(const ImVec2& thumb_size) {
    if (thumbs_requested_ || !HasThumbs() || !builder_) {
      return;
    }
    thumbs_requested_ = true;
    const Screen& screen = Top();
    const int first = screen.focus / PageSize() * PageSize();
    const int last = std::min(int(screen.entries.size()), first + PageSize());
    // Rendered at most 160 pixels high, and scaled up beyond that.
    const float fit = std::min(1.0f, 160.0f / std::max(1.0f, thumb_size.y));
    const int w = std::max(8, int(thumb_size.x * fit));
    const int h = std::max(8, int(thumb_size.y * fit));
    Camera camera = {1.0, 0.5, 0.35};
    if (screen.type == ScreenType::kItems) {
      camera = screen.camera;
    }
    for (int i = first; i < last; ++i) {
      if (auto applied = Applied(screen, screen.entries[i])) {
        builder_->RequestThumb(thumb_generation_, i, std::move(*applied), w, h, camera);
      }
    }
  }

  // --- Each frame: input, camera, builds ------------------------------------------------

  void Tick(ImGuiIO& io) {
    const double now = Seconds();
    const double dt = std::clamp(double(io.DeltaTime), 0.0, 0.25);
    if (!modal_) {
      PollPad(now);
      PollKeys();
    } else {
      PollModalPad();
    }
    if (stack_.empty() || close_) {
      return;
    }
    // Glide to the screen's view.
    const Camera& target = Top().camera;
    const double glide = 1.0 - std::pow(0.85, dt / 0.04);
    const double zoom = std::clamp(target.zoom * user_zoom_, 1.0, 6.0);
    camera_.zoom += (zoom - camera_.zoom) * glide;
    camera_.focus += (target.focus - camera_.focus) * glide;
    yaw_ += (target.yaw + user_yaw_ - yaw_) * glide;

    // The avatar trying on what is focused, once the focus rests.
    if (rebuild_at_ > 0 && now >= rebuild_at_) {
      rebuild_at_ = 0;
    }
    if (builder_) {
      if (rebuild_at_ == 0) {
        if (ModelPtr model = builder_->Model(preview_)) {
          shown_model_ = model;
          model_failed_ = false;
        } else if (builder_->Failed(preview_)) {
          model_failed_ = true;
        }
      }
      for (auto& thumb : builder_->TakeThumbs()) {
        if (thumb.generation != thumb_generation_) {
          continue;
        }
        const int slot = thumb.index % kThumbSlots;
        if (thumb_textures_[slot]) {
          SetImage(*thumb_textures_[slot], thumb.image);
          thumb_index_[slot] = thumb.index;
        }
      }
    }
  }

  void PollPad(double now) {
    const PadSnapshot pad = ReadPad();
    uint16_t buttons = pad.buttons;
    // The stick moves like the d-pad.
    if (pad.thumb_ly > kStickDeadZone) buttons |= kPadUp;
    if (pad.thumb_ly < -kStickDeadZone) buttons |= kPadDown;
    if (pad.thumb_lx < -kStickDeadZone) buttons |= kPadLeft;
    if (pad.thumb_lx > kStickDeadZone) buttons |= kPadRight;
    // Held when the editor opened: not a press until let go.
    if (pad_buttons_ == 0xFFFF) {
      pad_buttons_ = buttons;
      nav_held_ = buttons & (kPadUp | kPadDown | kPadLeft | kPadRight);
      nav_repeat_at_ = now + 1e9;
      return;
    }
    const uint16_t pressed = buttons & ~pad_buttons_;
    pad_buttons_ = buttons;
    // The triggers turn the avatar while held.
    user_yaw_ += (int(pad.right_trigger) - int(pad.left_trigger)) / 255.0 * 0.06;

    // A held direction repeats, after a pause.
    const uint16_t held = buttons & (kPadUp | kPadDown | kPadLeft | kPadRight);
    uint16_t move = 0;
    if (!held) {
      nav_held_ = 0;
    } else if (held != nav_held_) {
      nav_held_ = held;
      nav_repeat_at_ = now + 0.4;
      move = held;
    } else if (now >= nav_repeat_at_) {
      nav_repeat_at_ = now + 0.12;
      move = held;
    }
    if (move & kPadUp) Move(0, -1);
    if (move & kPadDown) Move(0, 1);
    if (move & kPadLeft) Move(-1, 0);
    if (move & kPadRight) Move(1, 0);
    if (pressed & rex::hid::kPadLeftShoulder) Page(-1);
    if (pressed & rex::hid::kPadRightShoulder) Page(1);
    if (pressed & rex::hid::kPadX) Undo();
    if (pressed & rex::hid::kPadA) {
      Activate();
    } else if (pressed & rex::hid::kPadB) {
      Back();
    }
  }

  void PollKeys() {
    if (ImGui::GetIO().WantTextInput) {
      return;
    }
    const bool ctrl = ImGui::GetIO().KeyCtrl;
    if (ctrl && ImGui::IsKeyPressed(ImGuiKey_Z, false)) {
      Undo();
      return;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) Move(0, -1);
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) Move(0, 1);
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) Move(-1, 0);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) Move(1, 0);
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) Page(-1);
    if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) Page(1);
    if (ImGui::IsKeyDown(ImGuiKey_Q)) user_yaw_ -= 0.05;
    if (ImGui::IsKeyDown(ImGuiKey_E)) user_yaw_ += 0.05;
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
        ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
      Activate();
    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
               ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
      Back();
    }
  }

  void PollModalPad() {
    Modal& modal = *modal_;
    const PadSnapshot pad = ReadPad();
    uint16_t buttons = pad.buttons;
    if (pad.thumb_lx < -kStickDeadZone) buttons |= kPadLeft;
    if (pad.thumb_lx > kStickDeadZone) buttons |= kPadRight;
    if (pad_buttons_ == 0xFFFF) {
      pad_buttons_ = buttons;
      return;
    }
    const uint16_t pressed = buttons & ~pad_buttons_;
    pad_buttons_ = buttons;
    const int count = int(modal.buttons.size());
    if ((pressed & kPadLeft) && modal.focus > 0) --modal.focus;
    if ((pressed & kPadRight) && modal.focus + 1 < count) ++modal.focus;
    if (!ImGui::GetIO().WantTextInput) {
      if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && modal.focus > 0) --modal.focus;
      if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && modal.focus + 1 < count) ++modal.focus;
    }
    if (pressed & rex::hid::kPadA) {
      Answer(modal.focus);
    } else if ((pressed & rex::hid::kPadB) && modal.cancel >= 0) {
      Answer(modal.cancel);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
               ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
      Answer(modal.focus);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && modal.cancel >= 0) {
      Answer(modal.cancel);
    }
  }

  // --- Layout ---------------------------------------------------------------------------

  float S(float v) const { return v * scale_; }
  float LegendHeight() const { return S(46); }
  ImVec4 AvatarRect() const {  // x, y, w, h
    return {0, 0, size_.x * 0.5f, std::max(1.0f, size_.y - LegendHeight())};
  }
  ImVec4 PanelRect() const {
    const float x = size_.x * 0.5f;
    return {x, S(24), std::max(1.0f, size_.x - x - S(32)),
            std::max(1.0f, size_.y - LegendHeight() - S(24))};
  }
  float HeaderHeight() const { return S(70); }
  ImVec4 GridRect() const {
    ImVec4 r = PanelRect();
    r.y += HeaderHeight();
    r.w = std::max(1.0f, r.w - HeaderHeight() - S(34));
    return r;
  }
  ImVec2 CellSize() const {
    const Screen& screen = Top();
    const ImVec4 grid = GridRect();
    const float gap = S(8);
    return {std::max(8.0f, (grid.z - gap * (screen.cols - 1)) / screen.cols),
            std::max(8.0f, (grid.w - gap * (screen.rows - 1)) / screen.rows)};
  }
  ImVec2 ThumbSize() const {
    const ImVec2 cell = CellSize();
    if (Top().type == ScreenType::kNewAvatar) {
      return cell;
    }
    const float side = std::min(cell.x, cell.y);
    return {side, side};
  }
  ImVec4 TileRect(int slot) const {
    const Screen& screen = Top();
    const ImVec4 grid = GridRect();
    const float gap = S(8);
    if (screen.type == ScreenType::kMenu || screen.type == ScreenType::kBodySize ||
        screen.type == ScreenType::kCustomColour) {
      const float h = std::min(S(54), (grid.w - gap * 7) / 8);
      return {grid.x, grid.y + slot * (h + gap), std::min(grid.z, S(440)), h};
    }
    const ImVec2 cell = CellSize();
    const int col = slot % screen.cols, row = slot / screen.cols;
    if (screen.type == ScreenType::kColours || screen.type == ScreenType::kVariants) {
      const float side = std::min(cell.x, cell.y);
      return {grid.x + col * (side + gap), grid.y + row * (side + gap), side, side};
    }
    return {grid.x + col * (cell.x + gap), grid.y + row * (cell.y + gap), cell.x, cell.y};
  }
  static bool Contains(const ImVec4& r, const ImVec2& p) {
    return p.x >= r.x && p.y >= r.y && p.x < r.x + r.z && p.y < r.y + r.w;
  }
  int HitTile(const ImVec2& p) const {
    const Screen& screen = Top();
    const int first = screen.focus / PageSize() * PageSize();
    const int last = std::min(int(screen.entries.size()), first + PageSize());
    for (int i = first; i < last; ++i) {
      if (Contains(TileRect(i - first), p)) {
        return i;
      }
    }
    return -1;
  }
  float BodyStepsLeft(const ImVec4& r) const {
    return r.x + r.z - S(40) - (5 * S(12) + 4 * S(10));
  }
  int BodyArrowAt(const ImVec4& r, float x) const {
    const float left = BodyStepsLeft(r) - S(30);
    if (x < left) {
      return 0;
    }
    return x < (left + r.x + r.z) / 2 ? -1 : 1;
  }

  // --- Mouse ------------------------------------------------------------------------------

  void Mouse(ImGuiIO& io) {
    const ImVec2 p = io.MousePos;
    const bool moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0;
    const ImVec4 avatar_rect = AvatarRect();
    if (dragging_) {
      user_yaw_ += io.MouseDelta.x * 0.012;
      if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        dragging_ = false;
      }
      return;
    }
    const int hit = HitTile(p);
    if (hit >= 0 && moved) {
      FocusEntry(hit);
    }
    if (hit >= 0 || legend_hit(p) >= 0) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    } else if (Contains(avatar_rect, p)) {
      ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      press_ = true;
      if (Contains(avatar_rect, p)) {
        dragging_ = true;
        return;
      }
    }
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left) && press_) {
      press_ = false;
      if (hit >= 0 && IsStepScreen()) {
        FocusEntry(hit);
        if (const int dir = BodyArrowAt(TileRect(hit - Top().focus / PageSize() * PageSize()), p.x)) {
          StepRow(dir);
        }
        return;
      }
      if (hit >= 0) {
        FocusEntry(hit);
        Activate();
        return;
      }
      switch (legend_hit(p)) {
        case 0:
          Activate();
          break;
        case 1:
          Back();
          break;
        case 2:
          Undo();
          break;
        default:
          break;
      }
      return;
    }
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
      Back();
      return;
    }
    if (io.MouseWheel != 0) {
      if (Contains(avatar_rect, p)) {
        user_zoom_ *= io.MouseWheel > 0 ? 1.15 : 1 / 1.15;
        user_zoom_ = std::clamp(user_zoom_, 0.4, 3.0);
      } else if (IsStepScreen()) {
        StepRow(io.MouseWheel > 0 ? 1 : -1);
      } else {
        Page(io.MouseWheel > 0 ? -1 : 1);
      }
    }
  }
  int legend_hit(const ImVec2& p) const {
    for (size_t i = 0; i < legend_rects_.size() && i < 3; ++i) {
      if (Contains(legend_rects_[i], p)) {
        return int(i);
      }
    }
    return -1;
  }

  // --- Drawing ----------------------------------------------------------------------------

  ImFont* Font(bool bold) const {
    if (bold && fonts_.bold) return fonts_.bold;
    if (fonts_.regular) return fonts_.regular;
    return ImGui::GetFont();
  }
  ImVec2 TextSize(bool bold, float size, const std::string& text) const {
    return Font(bold)->CalcTextSizeA(size, FLT_MAX, 0.0f, text.c_str());
  }
  void Text(ImDrawList* dl, bool bold, float size, ImVec2 pos, ImU32 colour,
            const std::string& text) const {
    dl->AddText(Font(bold), size, pos, colour, text.c_str());
  }
  // |text| shortened with an ellipsis to fit |room|.
  std::string Fit(bool bold, float size, std::string text, float room) const {
    const char* ellipsis = fonts_.fancy ? "\xE2\x80\xA6" : "...";
    while (TextSize(bold, size, text).x > room && text.size() > 2) {
      // Cut a whole UTF-8 character.
      size_t cut = text.size() - 1;
      while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
        --cut;
      }
      if (text.size() >= 3 && text.compare(text.size() - std::strlen(ellipsis),
                                           std::strlen(ellipsis), ellipsis) == 0) {
        text.erase(text.size() - std::strlen(ellipsis));
        cut = text.size() - 1;
        while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
          --cut;
        }
      }
      text = text.substr(0, cut) + ellipsis;
    }
    return text;
  }
  const char* ArrowLeft() const { return fonts_.fancy ? "\xE2\x80\xB9" : "<"; }
  const char* ArrowRight() const { return fonts_.fancy ? "\xE2\x80\xBA" : ">"; }

  void Paint(ImGuiIO& io) {
    size_ = io.DisplaySize;
    scale_ = std::clamp(size_.y / 900.0f, 0.6f, 2.5f);
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size_);
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##nacho_avatar_editor", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilledMultiColor({0, 0}, size_, kBackTop, kBackTop, kBackBottom, kBackBottom);
    if (!stack_.empty()) {
      if (!modal_) {
        Mouse(io);
      }
      if (!stack_.empty()) {
        DrawAvatar(dl);
        DrawScreen(dl);
        DrawLegend(dl);
      }
    }
    if (modal_) {
      DrawModal(dl);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
  }

  void DrawAvatar(ImDrawList* dl) {
    const ImVec4 rect = AvatarRect();
    const float cx = rect.x + rect.z / 2;
    // A soft glow behind the avatar.
    RadialGradient(dl, {cx, size_.y * 0.55f}, {size_.y * 0.55f, size_.y * 0.55f},
                   Rgba(110, 170, 255, 60), Rgba(110, 170, 255, 0));
    if (!shown_model_) {
      const std::string text = model_failed_ ? T("The avatar can't be shown.") : "...";
      const ImVec2 t = TextSize(false, S(16), text);
      Text(dl, false, S(16), {rect.x + (rect.z - t.x) / 2, rect.y + (rect.w - t.y) / 2}, kTextDim,
           text);
      return;
    }
    // Rendered at most 640 pixels high and scaled up beyond that.
    const float fit = std::min(1.0f, 640.0f / std::max(1.0f, rect.w));
    const int w = std::max(4, int(rect.z * fit));
    const int h = std::max(4, int(rect.w * fit));
    if (auto frame = renderer_->Take()) {
      SetImage(*main_texture_, frame->image);
      ground_ = frame->ground;
      ground_scale_ = frame->scale;
      frame_fit_ = fit;
    }
    ConsoleAvatarCamera camera;
    camera.zoom = camera_.zoom;
    camera.focus = camera_.focus;
    renderer_->Post(shown_model_, w, h, Seconds(), yaw_, camera);
    if (!main_texture_->ready()) {
      return;
    }
    const float k = float(ground_scale_) / frame_fit_;
    const float gy = rect.y + float(ground_) / frame_fit_;
    if (gy < rect.y + rect.w + k * 0.1f) {
      RadialGradient(dl, {cx, gy}, {k * 0.3f, k * 0.06f}, Rgba(0, 0, 0, 130), Rgba(0, 0, 0, 0));
    }
    dl->AddImage(main_texture_->ref(), {rect.x, rect.y}, {rect.x + rect.z, rect.y + rect.w});
  }

  void DrawScreen(ImDrawList* dl) {
    const Screen& screen = Top();
    const ImVec4 panel = PanelRect();
    std::string path;
    for (size_t i = 0; i + 1 < stack_.size(); ++i) {
      path += stack_[i].title + "  " + ArrowRight() + "  ";
    }
    Text(dl, false, S(13), {panel.x, panel.y}, kTextDim, path);
    Text(dl, true, S(28), {panel.x, panel.y + S(20)}, kText, screen.title);

    const int size = PageSize();
    const int first = screen.focus / size * size;
    const int last = std::min(int(screen.entries.size()), first + size);
    if (HasThumbs()) {
      RequestThumbs(ThumbSize());
    }
    for (int i = first; i < last; ++i) {
      DrawTile(dl, screen, i, TileRect(i - first));
    }

    const ImVec4 grid = GridRect();
    if (screen.type == ScreenType::kCustomColour) {
      const ImVec4 below = TileRect(int(screen.entries.size()));
      const float side = S(54);
      dl->AddRectFilled({below.x, below.y}, {below.x + side * 2, below.y + side},
                        ToImColor(FromHsv(screen.hsv)), S(6));
      dl->AddRect({below.x, below.y}, {below.x + side * 2, below.y + side}, kText, S(6));
      Text(dl, false, S(14), {below.x + side * 2 + S(12), below.y + side / 2 - S(8)}, kTextDim,
           T("A to keep it, B to go back"));
    }
    const int pages = (int(screen.entries.size()) + size - 1) / size;
    if (pages > 1) {
      Text(dl, false, S(14), {grid.x, grid.y + grid.w + S(10)}, kTextDim,
           Format(T("Page %d of %d"), screen.focus / size + 1, pages));
    }
    if (!screen.entries.empty() &&
        (screen.type == ScreenType::kColours || screen.type == ScreenType::kVariants)) {
      const std::string& label = screen.entries[screen.focus].label;
      if (!label.empty()) {
        const ImVec2 t = TextSize(true, S(16), label);
        Text(dl, true, S(16), {grid.x + grid.z - t.x, grid.y + grid.w + S(10)}, kText, label);
      }
    }
  }

  void DrawTile(ImDrawList* dl, const Screen& screen, int index, const ImVec4& r) {
    const Entry& e = screen.entries[index];
    const bool focus = index == screen.focus;
    const bool worn = IsWorn(screen, e);
    const ImVec2 a = {r.x, r.y}, b = {r.x + r.z, r.y + r.w};

    if (e.type == EntryType::kColour || e.type == EntryType::kVariant) {
      std::vector<uint32_t> colours;
      if (e.type == EntryType::kColour) {
        colours = {e.colour};
      } else {
        colours = {e.variant[0], e.variant[1], e.variant[2]};
      }
      const float inset = focus ? 0 : S(4);
      const float w = (r.z - 2 * inset) / colours.size();
      for (size_t c = 0; c < colours.size(); ++c) {
        dl->AddRectFilled({r.x + inset + w * c, r.y + inset},
                          {r.x + inset + w * (c + 1), r.y + r.w - inset}, ToImColor(colours[c]));
      }
      if (focus) {
        dl->AddRect(a, b, kTileFocus, 0, 0, S(3));
      }
      if (worn) {
        DrawMark(dl, r);
      }
      return;
    }

    dl->AddRectFilled(a, b, focus ? kTileFocus : kTile, S(6));
    const ImU32 text = focus ? kTextOnFocus : kText;

    if (screen.type == ScreenType::kBodySize) {
      DrawBodyRow(dl, index, r, text);
      return;
    }
    if (screen.type == ScreenType::kCustomColour) {
      DrawColourRow(dl, screen, index, r, text);
      return;
    }

    float text_x = r.x + S(14);
    if (HasThumbs()) {
      const ImVec2 thumb = ThumbSize();
      const int slot = index % kThumbSlots;
      Texture* texture = thumb_textures_[slot].get();
      if (texture && texture->ready() && thumb_index_[slot] == index) {
        dl->AddImage(texture->ref(), a, {r.x + thumb.x, r.y + thumb.y});
      }
      text_x = r.x + thumb.x + S(8);
    }
    if (screen.type != ScreenType::kNewAvatar) {
      const bool menu = screen.type == ScreenType::kMenu;
      const float size = S(menu ? 19 : 15);
      const float room = r.x + r.z - text_x - S(menu ? 28 : 22);
      const std::string label = Fit(menu, size, e.label, room);
      const ImVec2 t = TextSize(menu, size, label);
      Text(dl, menu, size, {text_x, r.y + (r.w - t.y) / 2}, text, label);
      if (menu && e.type == EntryType::kOpen) {
        Text(dl, true, size, {r.x + r.z - S(22), r.y + (r.w - t.y) / 2}, text, ArrowRight());
      }
    }
    if (worn) {
      DrawMark(dl, r);
    }
  }

  void DrawColourRow(ImDrawList* dl, const Screen& screen, int index, const ImVec4& r,
                     ImU32 text) {
    const std::string& label = screen.entries[index].label;
    const ImVec2 t = TextSize(true, S(18), label);
    Text(dl, true, S(18), {r.x + S(14), r.y + (r.w - t.y) / 2}, text, label);
    const float left = BodyStepsLeft(r);
    const float right = r.x + r.z - S(40);
    const float bar_h = S(14);
    const float y = r.y + (r.w - bar_h) / 2;
    const auto& hsv = screen.hsv;
    const int steps = index == 0 ? 6 : 1;
    for (int i = 0; i < steps; ++i) {
      std::array<double, 3> from = hsv, to = hsv;
      if (index == 0) {
        from[0] = i * 60.0;
        to[0] = (i + 1) * 60.0 - 0.001;
      } else {
        from[index] = 0;
        to[index] = 1;
      }
      const float x0 = left + (right - left) * i / steps;
      const float x1 = left + (right - left) * (i + 1) / steps;
      const ImU32 c0 = ToImColor(FromHsv(from)), c1 = ToImColor(FromHsv(to));
      dl->AddRectFilledMultiColor({x0, y}, {x1, y + bar_h}, c0, c1, c1, c0);
    }
    dl->AddRect({left, y}, {right, y + bar_h}, text);
    const double at = index == 0 ? hsv[0] / 360.0 : std::clamp(hsv[index], 0.0, 1.0);
    const float x = left + float((right - left) * at);
    dl->AddLine({x, y - S(4)}, {x, y + bar_h + S(4)}, text, S(3));
    Text(dl, true, S(18), {left - S(22), r.y + (r.w - t.y) / 2}, text, ArrowLeft());
    Text(dl, true, S(18), {right + S(8), r.y + (r.w - t.y) / 2}, text, ArrowRight());
  }

  void DrawMark(ImDrawList* dl, const ImVec4& r) {
    const float d = S(16);
    const float x = r.x + r.z - d - S(4), y = r.y + S(4);
    dl->AddCircleFilled({x + d / 2, y + d / 2}, d / 2, Rgba(120, 220, 140));
    dl->AddCircle({x + d / 2, y + d / 2}, d / 2, Rgba(10, 20, 36));
    dl->AddLine({x + d * 0.25f, y + d * 0.55f}, {x + d * 0.45f, y + d * 0.75f}, Rgba(10, 40, 20),
                S(2));
    dl->AddLine({x + d * 0.45f, y + d * 0.75f}, {x + d * 0.78f, y + d * 0.3f}, Rgba(10, 40, 20),
                S(2));
  }

  void DrawBodyRow(ImDrawList* dl, int index, const ImVec4& r, ImU32 text) {
    const uint32_t offset = index == 0 ? editing::kHeight : editing::kWeight;
    const int step = editing::BodyStep(editing::BodyScale(manifest_.data(), offset));
    const std::string& label = Top().entries[index].label;
    const ImVec2 t = TextSize(true, S(18), label);
    Text(dl, true, S(18), {r.x + S(14), r.y + (r.w - t.y) / 2}, text, label);
    const float d = S(12), gap = S(10);
    float x = BodyStepsLeft(r);
    const float y = r.y + (r.w - d) / 2;
    Text(dl, true, S(18), {x - S(22), r.y + (r.w - t.y) / 2}, text, ArrowLeft());
    for (int i = 0; i < 5; ++i) {
      if (i <= step) {
        dl->AddCircleFilled({x + d / 2, y + d / 2}, d / 2, text);
      } else {
        dl->AddCircle({x + d / 2, y + d / 2}, d / 2, text);
      }
      x += d + gap;
    }
    Text(dl, true, S(18), {x + S(4), r.y + (r.w - t.y) / 2}, text, ArrowRight());
  }

  void DrawLegend(ImDrawList* dl) {
    const float y = size_.y - LegendHeight();
    dl->AddRectFilled({0, y}, {size_.x, size_.y}, Rgba(0, 0, 0, 90));
    struct Item {
      const char* key;
      ImU32 colour;
      const char* text;
    };
    const bool root = stack_.size() == 1;
    const Item items[] = {
        {"A", Rgba(96, 176, 64), T("Choose")},
        {"B", Rgba(200, 60, 52), root ? T("Exit") : T("Back")},
        {"X", Rgba(52, 110, 200), T("Undo")},
        {"LT RT", Rgba(110, 116, 128), T("Turn")},
        {"LB RB", Rgba(110, 116, 128), T("Page")},
    };
    legend_rects_.clear();
    float x = S(24);
    const float cy = y + LegendHeight() / 2;
    for (const Item& item : items) {
      const float start = x;
      const ImVec2 k = TextSize(true, S(12), item.key);
      const float bh = k.y + S(6);
      const float bw = std::max(bh, k.x + S(12));
      dl->AddRectFilled({x, cy - bh / 2}, {x + bw, cy + bh / 2}, item.colour, bh / 2);
      Text(dl, true, S(12), {x + (bw - k.x) / 2, cy - k.y / 2}, IM_COL32_WHITE, item.key);
      x += bw + S(8);
      const ImVec2 t = TextSize(false, S(14), item.text);
      Text(dl, false, S(14), {x, cy - t.y / 2}, kText, item.text);
      x += t.x;
      legend_rects_.push_back({start, y, x - start, LegendHeight()});
      x += S(28);
    }
    const std::string hint = T("Mouse: click to choose, right click to go back, drag the avatar "
                               "to turn it, scroll to zoom");
    const ImVec2 h = TextSize(false, S(12), hint);
    if (x + h.x + S(24) < size_.x) {
      Text(dl, false, S(12), {size_.x - h.x - S(24), cy - h.y / 2}, kTextDim, hint);
    }
  }

  void DrawModal(ImDrawList* dl) {
    Modal& modal = *modal_;
    dl->AddRectFilled({0, 0}, size_, Rgba(0, 0, 0, 140));
    const float w = std::min(size_.x - S(40), S(520));
    const float pad = S(20);
    const float text_size = S(17);
    const ImVec2 text = Font(false)->CalcTextSizeA(text_size, FLT_MAX, w - 2 * pad,
                                                   modal.text.c_str());
    const float button_h = S(40);
    const float input_h = modal.text_input ? S(44) : 0;
    const float h = pad + text.y + pad + input_h + button_h + pad;
    const ImVec2 a = {(size_.x - w) / 2, (size_.y - h) / 2};
    dl->AddRectFilled(a, {a.x + w, a.y + h}, Rgba(30, 44, 68), S(8));
    dl->AddRect(a, {a.x + w, a.y + h}, Rgba(120, 190, 255, 120), S(8));
    dl->AddText(Font(false), text_size, {a.x + pad, a.y + pad}, kText, modal.text.c_str(), nullptr,
                w - 2 * pad);
    float y = a.y + pad + text.y + pad;
    if (modal.text_input) {
      ImGui::SetCursorScreenPos({a.x + pad, y});
      ImGui::PushItemWidth(w - 2 * pad);
      ImGui::PushFont(Font(false), S(18));
      if (modal.first_frame) {
        ImGui::SetKeyboardFocusHere();
      }
      ImGui::InputText("##outfit_name", modal.value.data(), modal.value.size());
      ImGui::PopFont();
      ImGui::PopItemWidth();
      y += input_h;
    }
    modal.first_frame = false;
    // The buttons, right to left from the box's edge.
    const int count = int(modal.buttons.size());
    float x = a.x + w - pad;
    std::vector<ImVec4> rects(count);
    for (int i = count - 1; i >= 0; --i) {
      const ImVec2 t = TextSize(true, S(16), modal.buttons[i]);
      const float bw = std::max(S(90), t.x + S(28));
      x -= bw;
      rects[i] = {x, y, bw, button_h};
      x -= S(10);
    }
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    int clicked = -1;
    for (int i = 0; i < count; ++i) {
      const ImVec4& r = rects[i];
      if (Contains(r, mouse) && (ImGui::GetIO().MouseDelta.x != 0 || ImGui::GetIO().MouseDelta.y != 0)) {
        modal.focus = i;
      }
      if (Contains(r, mouse) && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        clicked = i;
      }
      const bool focus = i == modal.focus;
      dl->AddRectFilled({r.x, r.y}, {r.x + r.z, r.y + r.w}, focus ? kTileFocus : kTile, S(6));
      const ImVec2 t = TextSize(true, S(16), modal.buttons[i]);
      Text(dl, true, S(16), {r.x + (r.z - t.x) / 2, r.y + (r.w - t.y) / 2},
           focus ? kTextOnFocus : kText, modal.buttons[i]);
    }
    if (clicked >= 0) {
      Answer(clicked);
    }
  }

  rex::hid::IInputSystem& input_;
  rex::kernel::TitleRuntime& title_;
  Fonts fonts_;

  std::unique_ptr<Builder> builder_;
  std::unique_ptr<Renderer> renderer_;
  std::unique_ptr<Texture> main_texture_;
  std::array<std::unique_ptr<Texture>, kThumbSlots> thumb_textures_;
  std::array<int, kThumbSlots> thumb_index_{};
  uint64_t thumb_generation_ = 1;
  bool thumbs_requested_ = false;

  Manifest manifest_, original_, preview_;
  std::vector<Manifest> undo_;
  std::vector<avatar::CatalogEntry> catalog_;
  // The items the game awarded to the profile.
  std::vector<const dcc::avatar_awards::Award*> awards_;
  std::vector<Screen> stack_;
  std::vector<Outfit> saved_outfits_;
  std::optional<Modal> modal_;
  ModelPtr shown_model_;
  bool model_failed_ = false;
  bool close_ = false;

  ImVec2 size_ = {1280, 720};
  float scale_ = 1.0f;
  std::vector<ImVec4> legend_rects_;
  Camera camera_;
  double yaw_ = 0.3, user_yaw_ = 0.0, user_zoom_ = 1.0;
  double rebuild_at_ = 0.0;
  double ground_ = 0, ground_scale_ = 1;
  float frame_fit_ = 1.0f;
  bool dragging_ = false, press_ = false;
  uint16_t pad_buttons_ = 0xFFFF, nav_held_ = 0;
  double nav_repeat_at_ = 0;
};

// --- Registration --------------------------------------------------------------

rex::hid::IInputSystem* g_input = nullptr;
rex::kernel::TitleRuntime* g_title = nullptr;
rex::ui::IUISystem* g_ui = nullptr;

std::unique_ptr<rex::ui::IDialog> MakeEditor(rex::ui::IUISystem& ui) {
  return std::make_unique<AvatarEditor>(*g_input, *g_title, dcc::ui::LoadFonts(ui.GetFonts()));
}

constexpr rex::ui::OverlayConfig kOverlays[] = {
    {"avatar", {rex::VirtualKey::kF6}, MakeEditor},
};

// Back + Y on player 1's controller opens the editor too.
std::atomic<bool> combo_held{false};
void WatchCombo(uint16_t buttons) {
  const bool held = (buttons & (rex::hid::kPadBack | rex::hid::kPadY)) ==
                    (rex::hid::kPadBack | rex::hid::kPadY);
  if (held && !combo_held.exchange(true)) {
    if (g_ui) {
      g_ui->PostTask([] { g_ui->ShowOverlay("avatar", true); });
    }
  } else if (!held) {
    combo_held = false;
  }
}

}  // namespace

namespace dcc {

void RegisterAvatarEditor(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input,
                          rex::kernel::TitleRuntime& title) {
  g_input = &input;
  g_title = &title;
  g_ui = &ui;
  if (auto added = ui.AddOverlays(kOverlays); !added) {
    REXLOG_WARN("Avatar editor: overlay not added ({})", added.error().message);
  }
}

bool AvatarEditorVisible() {
  return EditorOnScreen();
}

void RefreshProfilePictureSoon() {
  const dcc::Profile* active = dcc::ActiveProfile();
  if (!active) {
    return;
  }
  const dcc::Profile profile = *active;
  std::thread([profile] {
    std::error_code ec;
    const auto manifest_path = profile.dir / "manifest.bin";
    const auto picture_path = profile.dir / "avatar.thumb";
    if (!std::filesystem::exists(manifest_path, ec)) {
      return;
    }
    if (std::filesystem::exists(picture_path, ec) &&
        std::filesystem::last_write_time(picture_path, ec) >=
            std::filesystem::last_write_time(manifest_path, ec)) {
      return;
    }
    // After the game has started and built its own avatars.
    std::this_thread::sleep_for(std::chrono::seconds(20));
    Manifest manifest(editing::kManifestSize);
    std::ifstream in(manifest_path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(manifest.data()), std::streamsize(manifest.size()))) {
      return;
    }
    avatar::HostAvatar host;
    if (!avatar::BuildHostAvatar(manifest.data(), &host)) {
      return;
    }
    if (ModelPtr model = xe::ui::PrepareConsoleAvatar(host)) {
      SaveProfilePicture(*model, profile.dir);
      REXLOG_INFO("Profiles: drew the avatar of '{}' for the picker", profile.gamertag);
    }
  }).detach();
}

}  // namespace dcc

// ---------------------------------------------------------------------------
// The game's controller reads, held back while the editor is open
// ---------------------------------------------------------------------------
//
// The pad reads the game makes, for the editor (a snapshot of the pad, the
// Back + Y shortcut, and no input to the game while it is open) and so that a
// failed read gives the game an empty pad.
//
//                       original      title update
// XInputGetState        sub_823E0AE0  sub_822643E8  (user, state) -> XamInputGetState(user, 1, state)
// XInputGetStateEx      sub_823E0AD8  sub_822643E0  (user, flags, state) -> XamInputGetState
// XInputGetKeystroke    sub_823E0BB8  sub_822644C0  (user, reserved, keystroke)

#if DCC_TITLE_UPDATE
#define DCC_XINPUT_GET_STATE sub_822643E8
#define DCC_XINPUT_GET_STATE_EX sub_822643E0
#define DCC_XINPUT_GET_KEYSTROKE sub_822644C0
#else
#define DCC_XINPUT_GET_STATE sub_823E0AE0
#define DCC_XINPUT_GET_STATE_EX sub_823E0AD8
#define DCC_XINPUT_GET_KEYSTROKE sub_823E0BB8
#endif
// REX_DETOUR pastes the name, so the version's name is expanded first.
#define DCC_DETOUR(name, Ret, params) REX_DETOUR(name, Ret, params)

namespace {

uint8_t* GuestBytes(uint32_t address) {
  return address ? xe::guest_address_space().TranslateVirtual<uint8_t*>(address) : nullptr;
}

void AfterGetState(uint32_t user, uint32_t state_address, uint32_t result) {
  uint8_t* state = GuestBytes(state_address);
  if (!state) {
    return;
  }
  if (result != 0) {
    // A failed call leaves no stale input behind. Each frame the game ORs the
    // buttons of a second XInputGetStateEx (flags 8) into the pad's without
    // checking the result, and ReXGlue fails that call without touching the
    // state. In the title update that state is stack memory holding part of a
    // pointer (0x82C0: Y, RB and both stick clicks), so "restart chunk" read
    // as held and the avatar went back to the start as soon as it moved.
    std::memset(state, 0, 16);
    return;
  }
  // XINPUT_STATE: the packet number, then XINPUT_GAMEPAD (big endian):
  // buttons, the triggers, then the sticks.
  if ((user & 0xFF) == 0 || (user & 0xFF) == 0xFF) {
    const uint16_t buttons = uint16_t(state[4] << 8 | state[5]);
    const uint16_t lx = uint16_t(state[8] << 8 | state[9]);
    const uint16_t ly = uint16_t(state[10] << 8 | state[11]);
    pad_snapshot.store(uint64_t(buttons) | uint64_t(state[6]) << 16 | uint64_t(state[7]) << 24 |
                       uint64_t(lx) << 32 | uint64_t(ly) << 48);
    WatchCombo(buttons);
  }
  if (EditorOnScreen()) {
    std::memset(state + 4, 0, 12);
  }
}

}  // namespace

DCC_DETOUR(DCC_XINPUT_GET_STATE, u32, (u32 user, u32 state)) {
  const u32 result = original(user, state);
  AfterGetState(user, state, result);
  return result;
}

DCC_DETOUR(DCC_XINPUT_GET_STATE_EX, u32, (u32 user, u32 flags, u32 state)) {
  const u32 result = original(user, flags, state);
  AfterGetState(user, state, result);
  return result;
}

DCC_DETOUR(DCC_XINPUT_GET_KEYSTROKE, u32, (u32 user, u32 reserved, u32 keystroke)) {
  const u32 result = original(user, reserved, keystroke);
  if (result == 0 && EditorOnScreen()) {
    if (uint8_t* k = GuestBytes(keystroke)) {
      std::memset(k, 0, 8);
    }
    return 0x10D2;  // ERROR_EMPTY: no keystroke
  }
  return result;
}

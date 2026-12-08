// nacho-recomp: the console's guide sounds (see guide_sounds.h).
//
// The sounds are mixed on a thread of their own into one stream of the
// ReXGlue audio system, which the game's audio shares: the stream opens
// when a sound starts and closes once the sounds are done.

#include "guide_sounds.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <vector>

#include <rex/apu/audio_system.h>
#include <rex/kernel/title_paths.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/string/text.h>

namespace dcc::sounds {
namespace {

constexpr std::array<const char*, kTotal> kFiles = {
    "HUD_open.wav",      "HUD_close.wav",          "BladeOpen.wav",     "BladeSwitch_1.wav",
    "BladeSwitch_2.wav", "BladeSwitch_3.wav",      "BladeSwitch_4.wav", "btn_Focus.wav",
    "btn_Select.wav",    "btn_Back.wav",           "btn_InactiveFocus.wav",
    "btn_InactiveSelect.wav", "tab_Switch.wav",    "NotifyPopup.wav",
};

constexpr int kRate = 48000;
constexpr uint32_t kChannelSamples = rex::apu::kAudioChannelSamples;
constexpr float kLevel = 0.8f;   // the sounds against the game
constexpr int kQueueAhead = 3;   // frames kept queued, about 16 ms

// A sound at 48 kHz, mono.
using Clip = std::vector<float>;

struct Voice {
  const Clip* clip;
  size_t pos = 0;
};

struct Player {
  rex::apu::IAudioSystem* audio = nullptr;
  std::array<Clip, kTotal> clips;
  std::atomic<bool> loaded{false};
  std::atomic<int> found{0};
  std::atomic<bool> enabled{true};

  std::mutex mutex;
  std::condition_variable wake;
  std::vector<Voice> voices;
  bool stop = false;
  std::thread thread;
  std::thread loader;

  std::optional<rex::apu::AudioStreamID> stream;
  // Frames submitted and not played yet; the mix calls back for each played.
  std::shared_ptr<std::atomic<int>> queued = std::make_shared<std::atomic<int>>(0);
};

Player& Get() {
  static Player player;
  return player;
}

uint32_t Le32(const uint8_t* p) {
  return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}
uint16_t Le16(const uint8_t* p) {
  return uint16_t(p[0] | p[1] << 8);
}

// A 16-bit PCM WAV file, mixed down to mono and resampled to 48 kHz.
std::optional<Clip> ReadWav(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::nullopt;
  }
  std::vector<uint8_t> file((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  if (file.size() < 12 || std::memcmp(file.data(), "RIFF", 4) != 0 ||
      std::memcmp(file.data() + 8, "WAVE", 4) != 0) {
    return std::nullopt;
  }
  uint16_t format = 0, channels = 0, bits = 0;
  uint32_t rate = 0;
  const uint8_t* data = nullptr;
  size_t data_size = 0;
  for (size_t p = 12; p + 8 <= file.size();) {
    const uint32_t size = Le32(&file[p + 4]);
    const uint8_t* body = &file[p + 8];
    const size_t room = file.size() - (p + 8);
    if (std::memcmp(&file[p], "fmt ", 4) == 0 && size >= 16 && room >= 16) {
      format = Le16(body);
      channels = Le16(body + 2);
      rate = Le32(body + 4);
      bits = Le16(body + 14);
    } else if (std::memcmp(&file[p], "data", 4) == 0) {
      data = body;
      data_size = std::min<size_t>(size, room);
    }
    p += 8 + size + (size & 1);
  }
  if (format != 1 || bits != 16 || channels < 1 || channels > 2 || rate < 8000 || !data) {
    return std::nullopt;
  }
  const size_t frames = data_size / (2u * channels);
  std::vector<float> mono(frames);
  for (size_t i = 0; i < frames; ++i) {
    float sum = 0;
    for (uint16_t c = 0; c < channels; ++c) {
      sum += int16_t(Le16(data + (i * channels + c) * 2)) / 32768.0f;
    }
    mono[i] = sum / channels;
  }
  if (rate == uint32_t(kRate) || frames < 2) {
    return mono;
  }
  // Linear resampling is plenty for clicks and chimes.
  const double step = double(rate) / kRate;
  Clip clip(size_t(double(frames - 1) / step) + 1);
  for (size_t i = 0; i < clip.size(); ++i) {
    const double at = i * step;
    const size_t a = std::min(size_t(at), frames - 1);
    const size_t b = std::min(a + 1, frames - 1);
    const float t = float(at - double(a));
    clip[i] = mono[a] + (mono[b] - mono[a]) * t;
  }
  return clip;
}

void Load(Player& player) {
  const std::filesystem::path dir = Dir();
  int found = 0;
  for (int i = 0; i < kTotal; ++i) {
    if (auto clip = ReadWav(dir / kFiles[i])) {
      player.clips[i] = std::move(*clip);
      ++found;
    }
  }
  player.found = found;
  player.loaded = true;
  if (found == kTotal) {
    REXLOG_INFO("Guide: the console's sounds come from {}", rex::string::PathToUTF8(dir));
  } else if (found > 0) {
    REXLOG_WARN("Guide: {} of the {} console sounds are in {}", found, kTotal,
                rex::string::PathToUTF8(dir));
  } else {
    REXLOG_INFO("Guide: no console sounds (tools/prepare_sounds.py puts them in sounds/), the "
                "guide is silent");
  }
}

void Run(Player& player) {
  std::array<float, rex::apu::kAudioFrameSamples> frame{};
  auto idle_since = std::chrono::steady_clock::now();
  std::unique_lock lock(player.mutex);
  while (!player.stop) {
    if (player.voices.empty() && !player.stream) {
      player.wake.wait(lock, [&] { return player.stop || !player.voices.empty(); });
      continue;
    }
    if (!player.stream && !player.voices.empty()) {
      player.queued->store(0);
      auto queued = player.queued;
      auto opened = player.audio->OpenStream([queued] { queued->fetch_sub(1); });
      if (!opened) {
        REXLOG_WARN("Guide: no audio stream for the sounds, {}", opened.error().message);
        player.voices.clear();
        continue;
      }
      player.stream = *opened;
      REXLOG_DEBUG("Guide: sound stream {} opened", uint32_t(*player.stream));
    }
    while (player.queued->load() < kQueueAhead && !player.voices.empty()) {
      frame.fill(0.0f);
      for (Voice& v : player.voices) {
        const Clip& clip = *v.clip;
        const size_t n = std::min<size_t>(kChannelSamples, clip.size() - v.pos);
        for (size_t i = 0; i < n; ++i) {
          const float s = clip[v.pos + i] * kLevel;
          frame[i] += s;                   // front left
          frame[kChannelSamples + i] += s; // front right
        }
        v.pos += n;
      }
      std::erase_if(player.voices, [](const Voice& v) { return v.pos >= v.clip->size(); });
      if (!player.audio->Submit(*player.stream, rex::apu::AudioFrame(frame))) {
        break;
      }
      player.queued->fetch_add(1);
      idle_since = std::chrono::steady_clock::now();
    }
    if (player.voices.empty() && player.queued->load() <= 0 &&
        std::chrono::steady_clock::now() - idle_since > std::chrono::seconds(1)) {
      REXLOG_DEBUG("Guide: sound stream {} closed", uint32_t(*player.stream));
      player.audio->CloseStream(*player.stream);
      player.stream.reset();
      continue;
    }
    player.wake.wait_for(lock, std::chrono::milliseconds(2));
  }
  if (player.stream) {
    player.audio->CloseStream(*player.stream);
    player.stream.reset();
  }
}

}  // namespace

std::filesystem::path Dir() {
  std::vector<std::filesystem::path> dirs;
  if (const char* env = std::getenv("DCC_SOUNDS_DIR")) {
    dirs.emplace_back(env);
  }
  std::error_code ec;
  dirs.emplace_back(std::filesystem::current_path(ec) / "sounds");
  if (auto* runtime = REX_RUNTIME()) {
    const auto root = runtime->GetTitlePaths().game_root.Get();
    if (!root.empty()) {
      std::filesystem::path game = std::filesystem::absolute(root, ec).lexically_normal();
      if (!game.has_filename()) {
        game = game.parent_path();  // "assets/"
      }
      dirs.emplace_back(game.parent_path() / "sounds");
    }
  }
  for (const auto& dir : dirs) {
    if (std::filesystem::exists(dir / kFiles[0], ec)) {
      return dir;
    }
  }
  return dirs.front();
}

void Init(rex::apu::IAudioSystem& audio) {
  Player& player = Get();
  if (player.audio) {
    return;
  }
  player.audio = &audio;
  player.stop = false;
  player.loader = std::thread([&player] { Load(player); });
  player.thread = std::thread([&player] { Run(player); });
}

void Shutdown() {
  Player& player = Get();
  if (!player.audio) {
    return;
  }
  {
    std::lock_guard lock(player.mutex);
    player.stop = true;
    player.voices.clear();
  }
  player.wake.notify_all();
  if (player.thread.joinable()) {
    player.thread.join();
  }
  if (player.loader.joinable()) {
    player.loader.join();
  }
  player.audio = nullptr;
}

void Play(Sound sound) {
  Player& player = Get();
  const int index = int(sound);
  if (!player.audio || !player.loaded || !player.enabled || index < 0 || index >= kTotal ||
      player.clips[index].empty()) {
    return;
  }
  {
    std::lock_guard lock(player.mutex);
    if (player.stop) {
      return;
    }
    player.voices.push_back({&player.clips[index]});
  }
  player.wake.notify_all();
}

void SetEnabled(bool enabled) {
  Get().enabled = enabled;
}

int Found() {
  return Get().found;
}

}  // namespace dcc::sounds

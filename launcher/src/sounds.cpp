// nacho-recomp launcher: the guide's sounds (see sounds.h).

#include "sounds.h"

#include <SDL3/SDL.h>

#include "runner.h"

namespace nacho {

namespace {

// The files of each sound, as tools/prepare_sounds.py names them.
const std::vector<const char*>& Files(Sound sound) {
  static const std::vector<const char*> kFiles[size_t(Sound::kCount)] = {
      {"HUD_open.wav"},
      {"BladeOpen.wav"},
      {"BladeSwitch_1.wav", "BladeSwitch_2.wav", "BladeSwitch_3.wav", "BladeSwitch_4.wav"},
      {"btn_Focus.wav"},
      {"btn_Select.wav"},
      {"btn_Back.wav"},
      {"btn_InactiveSelect.wav"},
      {"NotifyPopup.wav"},
  };
  return kFiles[size_t(sound)];
}

constexpr SDL_AudioSpec kSpec = {SDL_AUDIO_F32, 2, 48000};

}  // namespace

Sounds::Sounds(const std::filesystem::path& folder) {
  std::error_code ec;
  if (!std::filesystem::is_directory(folder, ec)) {
    return;
  }
  bool any = false;
  for (size_t i = 0; i < size_t(Sound::kCount); ++i) {
    for (const char* name : Files(Sound(i))) {
      const std::string path = Utf8(folder / name);
      SDL_AudioSpec spec;
      Uint8* data = nullptr;
      Uint32 size = 0;
      if (!SDL_LoadWAV(path.c_str(), &spec, &data, &size)) {
        continue;
      }
      Uint8* converted = nullptr;
      int converted_size = 0;
      if (SDL_ConvertAudioSamples(&spec, data, int(size), &kSpec, &converted, &converted_size)) {
        samples_[i].emplace_back(converted, converted + converted_size);
        SDL_free(converted);
        any = true;
      }
      SDL_free(data);
    }
  }
  if (!any || !SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    return;
  }
  stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &kSpec, nullptr, nullptr);
  if (stream_) {
    SDL_ResumeAudioStreamDevice(stream_);
  }
}

Sounds::~Sounds() {
  if (stream_) {
    SDL_DestroyAudioStream(stream_);
  }
}

void Sounds::Play(Sound sound) {
  auto& takes = samples_[size_t(sound)];
  if (!stream_ || takes.empty()) {
    return;
  }
  const auto& data = takes[size_t(sound == Sound::kBladeSwitch ? switch_++ % takes.size() : 0)];
  // A new sound cuts the one before it short, as the guide's do.
  SDL_ClearAudioStream(stream_);
  SDL_PutAudioStreamData(stream_, data.data(), int(data.size()));
}

}  // namespace nacho

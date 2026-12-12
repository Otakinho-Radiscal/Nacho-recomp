// nacho-recomp launcher: the guide's sounds, when they are in sounds/.
//
// tools/prepare_sounds.py takes them out of the console's system update; the
// launcher plays the same ones as the guide in the game, and is quiet without
// them.

#pragma once

#include <filesystem>
#include <vector>

struct SDL_AudioStream;

namespace nacho {

enum class Sound { kOpen, kBladeOpen, kBladeSwitch, kFocus, kSelect, kBack, kInactive, kNotify, kCount };

class Sounds {
 public:
  explicit Sounds(const std::filesystem::path& folder);
  ~Sounds();
  Sounds(const Sounds&) = delete;
  Sounds& operator=(const Sounds&) = delete;

  // Plays |sound| over whatever was playing.
  void Play(Sound sound);
  bool loaded() const { return stream_ != nullptr; }

 private:
  SDL_AudioStream* stream_ = nullptr;
  std::vector<std::vector<unsigned char>> samples_[size_t(Sound::kCount)];
  int switch_ = 0;  // the blade switch sound has four takes
};

}  // namespace nacho

// nacho-recomp: the console's own guide sounds, for the guide and its
// pop-ups.
//
// The sounds are not part of the port: tools/prepare_sounds.py takes them out
// of the player's Xbox 360 system update ($SystemUpdate/su20076000_00000000)
// into sounds/ as WAV files. They are found in DCC_SOUNDS_DIR, ./sounds or
// next to the game's folder. Without them the guide is silent.

#pragma once

#include <filesystem>

namespace rex::apu {
class IAudioSystem;
}

namespace dcc::sounds {

enum class Sound {
  kGuideOpen,      // HUD_open
  kGuideClose,     // HUD_close
  kBladeOpen,      // BladeOpen
  kBladeSwitch1,   // BladeSwitch_1 .. _4
  kBladeSwitch2,
  kBladeSwitch3,
  kBladeSwitch4,
  kFocus,          // btn_Focus
  kSelect,         // btn_Select
  kBack,           // btn_Back
  kInactiveFocus,  // btn_InactiveFocus
  kInactiveSelect, // btn_InactiveSelect
  kTabSwitch,      // tab_Switch
  kNotify,         // NotifyPopup: an achievement
  kCount
};

// Reads the sounds in the background and plays them through |audio|.
void Init(rex::apu::IAudioSystem& audio);

// Stops the player; call before the audio system goes.
void Shutdown();

// Plays |sound| over what is playing. Nothing when it wasn't found or the
// sounds are off.
void Play(Sound sound);

// Turns the sounds on and off (the guide.sounds setting).
void SetEnabled(bool enabled);

// How many of the sounds were found, once they are read.
int Found();
constexpr int kTotal = int(Sound::kCount);

// The folder the sounds are read from.
std::filesystem::path Dir();

}  // namespace dcc::sounds

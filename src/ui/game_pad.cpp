// nacho-recomp: player 1's controller as the game reads it (see game_pad.h).

#include "game_pad.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/ppc/hook.h>

#if DCC_HAS_SDL3
#include <SDL3/SDL.h>
#endif

#include "../avatar/xe_compat.h"

namespace dcc::pad {
namespace {

double Seconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// buttons | left trigger << 16 | right trigger << 24 | lx << 32 | ly << 48
std::atomic<uint64_t> snapshot{0};

// Each player's pad, when the game last read one for that player, and when A
// or Start last went down on it.
constexpr uint32_t kUsers = 4;
std::atomic<uint64_t> user_snapshot[kUsers] = {0, 0, 0, 0};
std::atomic<double> user_read_at[kUsers] = {-100.0, -100.0, -100.0, -100.0};
std::atomic<double> user_join_at[kUsers] = {-100.0, -100.0, -100.0, -100.0};

void StoreUser(uint32_t user, uint64_t value) {
  if (user >= kUsers) {
    return;
  }
  constexpr uint16_t kJoin = rex::hid::kPadA | rex::hid::kPadStart;
  const uint16_t before = uint16_t(user_snapshot[user].exchange(value));
  const double now = Seconds();
  user_read_at[user].store(now);
  if ((uint16_t(value) & kJoin) & ~before) {
    user_join_at[user].store(now);
  }
}

State Unpack(uint64_t v) {
  State pad;
  pad.buttons = uint16_t(v);
  pad.left_trigger = uint8_t(v >> 16);
  pad.right_trigger = uint8_t(v >> 24);
  pad.thumb_lx = int16_t(uint16_t(v >> 32));
  pad.thumb_ly = int16_t(uint16_t(v >> 48));
  return pad;
}

// When each screen last drew a frame.
std::atomic<double> last_draw[size_t(Screen::kCount)] = {-1.0, -1.0};
static_assert(size_t(Screen::kCount) == 2);

struct Shortcut {
  uint16_t buttons;
  std::function<void()> fn;
  bool held = false;
};
std::mutex shortcuts_mutex;
std::vector<Shortcut> shortcuts;

void WatchShortcuts(uint16_t buttons) {
  std::vector<std::function<void()>> fire;
  {
    std::lock_guard lock(shortcuts_mutex);
    for (Shortcut& s : shortcuts) {
      const bool held = (buttons & s.buttons) == s.buttons;
      if (held && !s.held) {
        fire.push_back(s.fn);
      }
      s.held = held;
    }
  }
  for (auto& fn : fire) {
    fn();
  }
}

// The battery: shown | (bars + 1) << 8.
std::atomic<rex::hid::IInputSystem*> input_system{nullptr};
std::atomic<uint32_t> battery{0};
std::atomic<double> battery_read_at{-100.0};

// Asks for player 1's battery: the SDL gamepad that is player 1's pad (the
// same vendor and product, player index 0 first) and its power state. Only
// from the game's own pad reads, and only while the guide is up.
void ReadBatteryNow() {
  rex::hid::IInputSystem* input = input_system.load();
  if (!input) {
    return;
  }
  uint32_t value = 0;
#if DCC_HAS_SDL3
  const auto info = input->GetPadInfo(0);
  int count = 0;
  SDL_JoystickID* ids = SDL_GetGamepads(&count);
  SDL_Gamepad* chosen = nullptr;
  for (int i = 0; ids && i < count; ++i) {
    SDL_Gamepad* gamepad = SDL_GetGamepadFromID(ids[i]);
    if (!gamepad) {
      continue;
    }
    if (info && info->vendor && (SDL_GetGamepadVendor(gamepad) != info->vendor ||
                                 SDL_GetGamepadProduct(gamepad) != info->product)) {
      continue;
    }
    if (!chosen || SDL_GetGamepadPlayerIndex(gamepad) == 0) {
      chosen = gamepad;
    }
  }
  SDL_free(ids);
  if (chosen) {
    int percent = -1;
    const SDL_PowerState power = SDL_GetGamepadPowerInfo(chosen, &percent);
    const bool wireless =
        SDL_GetGamepadConnectionState(chosen) == SDL_JOYSTICK_CONNECTION_WIRELESS;
    // On a cable (charging or not) the battery isn't shown, as on a console.
    const bool on_battery = power == SDL_POWERSTATE_ON_BATTERY ||
                            (wireless && power == SDL_POWERSTATE_UNKNOWN);
    if (on_battery) {
      const int bars = percent < 0 ? -1 : std::min(4, (percent + 24) / 25);
      value = 1u | uint32_t(bars + 1) << 8;
    }
  }
#endif
  battery.store(value);
}

// A new reading of player 1's pad: the snapshot, and the shortcuts.
void Store(uint64_t value) {
  snapshot.store(value);
  WatchShortcuts(uint16_t(value));
}

}  // namespace

Battery ReadBattery() {
  const uint32_t value = battery.load();
  Battery out;
  out.shown = value & 1;
  out.bars = int(value >> 8) - 1;
  return out;
}

void SetInput(rex::hid::IInputSystem* input) {
  input_system.store(input);
}

State Read() {
  return Unpack(snapshot.load());
}

State ReadAny() {
  State any = Read();
  int reach = std::abs(int(any.thumb_lx)) + std::abs(int(any.thumb_ly));
  for (uint32_t user = 1; user < kUsers; ++user) {
    if (!Connected(user)) {
      continue;
    }
    const State pad = Unpack(user_snapshot[user].load());
    any.buttons |= pad.buttons;
    any.left_trigger = std::max(any.left_trigger, pad.left_trigger);
    any.right_trigger = std::max(any.right_trigger, pad.right_trigger);
    const int pushed = std::abs(int(pad.thumb_lx)) + std::abs(int(pad.thumb_ly));
    if (pushed > reach) {
      reach = pushed;
      any.thumb_lx = pad.thumb_lx;
      any.thumb_ly = pad.thumb_ly;
    }
  }
  return any;
}

bool Connected(uint32_t user) {
  return user < kUsers && Seconds() - user_read_at[user].load() < 1.0;
}

int LastJoinPress(uint32_t users, double within) {
  int found = -1;
  double latest = Seconds() - within;
  for (uint32_t user = 0; user < kUsers; ++user) {
    const double at = user_join_at[user].load();
    if ((users >> user & 1) && at >= latest) {
      latest = at;
      found = int(user);
    }
  }
  return found;
}

void MarkDrawn(Screen screen) {
  last_draw[size_t(screen)].store(Seconds());
}

bool OnScreen(Screen screen) {
  return Seconds() - last_draw[size_t(screen)].load() < 0.3;
}

bool AnyOnScreen() {
  for (size_t i = 0; i < size_t(Screen::kCount); ++i) {
    if (OnScreen(Screen(i))) {
      return true;
    }
  }
  return false;
}

void OnPress(uint16_t buttons, std::function<void()> fn) {
  std::lock_guard lock(shortcuts_mutex);
  shortcuts.push_back({buttons, std::move(fn)});
}

}  // namespace dcc::pad

// ---------------------------------------------------------------------------
// The game's controller reads
// ---------------------------------------------------------------------------
//
// The pad reads the game makes: no input to the game while one of the port's
// screens is open, no Guide button, and an empty pad when a read fails.
//
//                       original      title update 1  title update 2
// XInputGetState        sub_823E0AE0  sub_82264968    sub_822643E8  (user, state) -> XamInputGetState(user, 1, state)
// XInputGetStateEx      sub_823E0AD8  sub_82264960    sub_822643E0  (user, flags, state) -> XamInputGetState
// XInputGetKeystroke    sub_823E0BB8  sub_82264A40    sub_822644C0  (user, reserved, keystroke)

#if DCC_TITLE_UPDATE == 2
#define DCC_XINPUT_GET_STATE sub_822643E8
#define DCC_XINPUT_GET_STATE_EX sub_822643E0
#define DCC_XINPUT_GET_KEYSTROKE sub_822644C0
#elif DCC_TITLE_UPDATE == 1
#define DCC_XINPUT_GET_STATE sub_82264968
#define DCC_XINPUT_GET_STATE_EX sub_82264960
#define DCC_XINPUT_GET_KEYSTROKE sub_82264A40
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
  const uint16_t buttons = uint16_t(state[4] << 8 | state[5]);
  const uint16_t lx = uint16_t(state[8] << 8 | state[9]);
  const uint16_t ly = uint16_t(state[10] << 8 | state[11]);
  const uint64_t packed = uint64_t(buttons) | uint64_t(state[6]) << 16 |
                          uint64_t(state[7]) << 24 | uint64_t(lx) << 32 | uint64_t(ly) << 48;
  dcc::pad::StoreUser(user & 0xFF, packed);
  if ((user & 0xFF) == 0 || (user & 0xFF) == 0xFF) {
    dcc::pad::Store(packed);
    // The battery, every few seconds while the guide is up.
    const double now = dcc::pad::Seconds();
    if (dcc::pad::OnScreen(dcc::pad::Screen::kGuide) &&
        now - dcc::pad::battery_read_at.load() > 3.0) {
      dcc::pad::battery_read_at.store(now);
      dcc::pad::ReadBatteryNow();
    }
  }
  if (dcc::pad::AnyOnScreen()) {
    std::memset(state + 4, 0, 12);
  } else if (buttons & rex::hid::kPadGuide) {
    // The Guide button belongs to the system, as on a console: the game
    // never sees it.
    const uint16_t without = buttons & ~rex::hid::kPadGuide;
    state[4] = uint8_t(without >> 8);
    state[5] = uint8_t(without);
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
  if (result == 0 && dcc::pad::AnyOnScreen()) {
    if (uint8_t* k = GuestBytes(keystroke)) {
      std::memset(k, 0, 8);
    }
    return 0x10D2;  // ERROR_EMPTY: no keystroke
  }
  return result;
}

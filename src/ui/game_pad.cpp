// nacho-recomp: player 1's controller as the game reads it (see game_pad.h).

#include "game_pad.h"

#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/ppc/hook.h>

#include "../avatar/xe_compat.h"

namespace dcc::pad {
namespace {

double Seconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

// buttons | left trigger << 16 | right trigger << 24 | lx << 32 | ly << 48
std::atomic<uint64_t> snapshot{0};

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

// The thread that reads the pad.
struct Reader {
  std::mutex mutex;
  std::condition_variable wake;
  bool stop = false;
  std::thread thread;
};
Reader reader;

// When the game last read player 1's pad.
std::atomic<double> last_guest_read{-1.0};

// A new reading of player 1's pad: the snapshot, and the shortcuts.
void Store(uint64_t value) {
  snapshot.store(value);
  WatchShortcuts(uint16_t(value));
}

// Reads the pad only while one of the port's screens is up and the game has
// stopped reading it. Never before the game runs: the profile picker reads
// the pad from the UI thread, and a read here waits for the UI thread (the
// SDL driver pumps its events there) while holding the input system.
void ReadLoop(rex::hid::IInputSystem* input) {
  std::unique_lock lock(reader.mutex);
  while (!reader.stop) {
    reader.wake.wait_for(lock, std::chrono::milliseconds(16));
    if (reader.stop || !AnyOnScreen() || Seconds() - last_guest_read.load() < 0.1) {
      continue;
    }
    lock.unlock();
    uint64_t value = 0;
    if (auto reading = input->GetState(0)) {
      const rex::hid::PadState& pad = reading->state;
      value = uint64_t(pad.buttons) | uint64_t(pad.left_trigger) << 16 |
              uint64_t(pad.right_trigger) << 24 | uint64_t(uint16_t(pad.thumb_lx)) << 32 |
              uint64_t(uint16_t(pad.thumb_ly)) << 48;
    }
    Store(value);
    lock.lock();
  }
}

}  // namespace

void Start(rex::hid::IInputSystem& input) {
  std::lock_guard lock(reader.mutex);
  if (reader.thread.joinable()) {
    return;
  }
  reader.stop = false;
  reader.thread = std::thread(ReadLoop, &input);
}

void Stop() {
  {
    std::lock_guard lock(reader.mutex);
    reader.stop = true;
  }
  reader.wake.notify_all();
  if (reader.thread.joinable()) {
    reader.thread.join();
  }
}

State Read() {
  const uint64_t v = snapshot.load();
  State pad;
  pad.buttons = uint16_t(v);
  pad.left_trigger = uint8_t(v >> 16);
  pad.right_trigger = uint8_t(v >> 24);
  pad.thumb_lx = int16_t(uint16_t(v >> 32));
  pad.thumb_ly = int16_t(uint16_t(v >> 48));
  return pad;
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
  const uint16_t buttons = uint16_t(state[4] << 8 | state[5]);
  if ((user & 0xFF) == 0 || (user & 0xFF) == 0xFF) {
    const uint16_t lx = uint16_t(state[8] << 8 | state[9]);
    const uint16_t ly = uint16_t(state[10] << 8 | state[11]);
    dcc::pad::Store(uint64_t(buttons) | uint64_t(state[6]) << 16 | uint64_t(state[7]) << 24 |
                    uint64_t(lx) << 32 | uint64_t(ly) << 48);
    dcc::pad::last_guest_read.store(dcc::pad::Seconds());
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

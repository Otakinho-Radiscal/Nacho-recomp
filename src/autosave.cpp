// nacho-recomp: save the progress when the player leaves the results of a race.
//
// The game keeps each player's progress (the best time of each level, and the medals and levels
// that follow from it) in memory. When a race improves it, the game sets a flag on the player, and
// only the main menu writes it: the menu's script calls the WritePendingProfiles native, which
// writes every signed-in player whose flag is set. Playing level after level without going back to
// the main menu, then closing the game, lost every race since the last visit to it.
//
// Writing at the finish line would happen during the avatar's celebration, so the write waits for
// the player to leave the results: the menus call SetLvlConfNextLevel for the next level,
// SetLvlConfReplay to race again and SetLvlConfTrack to start a level picked from the list. Each of
// those natives asks for a save, and every signed-in player whose flag is set is written the way
// WritePendingProfiles writes it (the profile settings, and in the title update the
// dcc_game_progress save too). The game clears the flag when the profile settings write ends well.
//
// A player whose profile has a write in flight waits for it: the player's profile tick, which runs
// every frame and is where the game sees the write end, tries again after it. If that write cleared
// the flag, it saved the progress and there is nothing left to do.

#include "dcc_funcs.h"

#include <array>
#include <atomic>

#include <rex/logging/log_category.h>
#include <rex/ppc/hook.h>

#if DCC_TITLE_UPDATE
// GUIXA natives (vtable slots 0x1BC, 0x1C0 and 0x1C8).
#define DCC_SET_NEXT_LEVEL sub_829DB2B0
#define DCC_SET_REPLAY sub_829DB250
#define DCC_SET_TRACK sub_829DCF18
// Profile tick: vtable slot 0x20 of the player's profile object (at +1096). Polls the profile's
// writes, then updates the player.
#define DCC_PROFILE_TICK sub_8297D6E8
// Writes one player's progress (what WritePendingProfiles calls for each player).
#define DCC_WRITE_PROGRESS sub_8297BE00
#else
// GUIXA natives (vtable slots 0x1B4, 0x1B8 and 0x1C0).
#define DCC_SET_NEXT_LEVEL sub_821A3368
#define DCC_SET_REPLAY sub_821A33C8
#define DCC_SET_TRACK sub_821A35D8
#define DCC_PROFILE_TICK sub_822317D0
#define DCC_WRITE_PROGRESS sub_82231BF0
#endif

// The generated names are pasted into other names, so the version's name is expanded first.
#define DCC_IMP(name) DCC_IMP_(name)
#define DCC_IMP_(name) __imp__##name
#define DCC_HOOK_RAW(name) REX_HOOK_RAW(name)

namespace {

// Where the player objects live, and what WritePendingProfiles and IsAnyProfileSaving read from
// them.
struct ProgressLayout {
  u32 players;                // Holds the address of the array of the 4 player objects.
  u32 profile;                // The player's profile object; its vtable slot 1 says signed in.
  u32 progress_changed;       // Byte set when a race improves the player's progress.
  std::array<u32, 2> writes;  // States of the profile's asynchronous writes, 0 when idle.
  u32 save_state;             // State of the dcc_game_progress save (title update only), 0 when idle.
};

#if DCC_TITLE_UPDATE
constexpr ProgressLayout kLayout{0x82C047A0, 1096, 5708, {2148, 2156}, 14376};
#else
constexpr ProgressLayout kLayout{0x82B5CAA4, 1096, 2572, {2152, 0}, 0};
#endif

constexpr u32 kPlayers = 4;

// What asked for each player's save, until the save is done or there is nothing to save.
std::array<std::atomic<const char*>, kPlayers> requested{};
// Whether that save is waiting for a profile write in flight.
std::array<std::atomic<bool>, kPlayers> waiting{};

u32 PlayerAt(u8* base, u32 index) {
  const u32 players = REX_LOAD_U32(kLayout.players);
  return players ? REX_LOAD_U32(players + index * 4) : 0;
}

bool IsSignedIn(PPCContext& ctx, u8* base, u32 player) {
  const u32 object = player + kLayout.profile;
  const u32 vtable = REX_LOAD_U32(object);
  if (vtable == 0) {
    return false;
  }
  ctx.r3.u64 = object;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(vtable + 4));
  return (ctx.r3.u32 & 0xFF) != 0;
}

bool IsSaving(u8* base, u32 player) {
  for (const u32 write : kLayout.writes) {
    if (write != 0 && REX_LOAD_U32(player + write) != 0) {
      return true;
    }
  }
  return kLayout.save_state != 0 && REX_LOAD_U32(player + kLayout.save_state) != 0;
}

// Writes a player whose save was asked for. Keeps the request while the profile is busy.
void TrySave(PPCContext& ctx, u8* base, u32 index, u32 player) {
  const char* next = requested[index].load();
  if (next == nullptr) {
    return;
  }
  if (player == 0 || REX_LOAD_U8(player + kLayout.progress_changed) == 0) {
    // A write that ends well clears the flag, so a write in flight may have saved it already.
    if (waiting[index]) {
      REXLOG_INFO("Autosave: the write in flight saved the progress of player {}", index + 1);
    }
    requested[index] = nullptr;
    waiting[index] = false;
    return;
  }
  if (!IsSignedIn(ctx, base, player)) {
    requested[index] = nullptr;
    waiting[index] = false;
    return;
  }
  if (IsSaving(base, player)) {
    if (!waiting[index]) {
      REXLOG_INFO("Autosave: player {} has a profile write in flight, saving when it ends",
                  index + 1);
    }
    waiting[index] = true;
    return;
  }
  requested[index] = nullptr;
  waiting[index] = false;
  ctx.r3.u64 = player;
  DCC_WRITE_PROGRESS(ctx, base);
  REXLOG_INFO("Autosave: saved the progress of player {} before {}", index + 1, next);
}

// Asks for every player's save, writes those that can be written now, then runs the native as the
// script called it. The guest functions called here keep the nonvolatile registers; the native's
// arguments and return address are put back.
template <PPCFunc* Original>
void SaveThenRun(PPCContext& ctx, u8* base, const char* next) {
  const u64 r3 = ctx.r3.u64, r4 = ctx.r4.u64, r5 = ctx.r5.u64, r6 = ctx.r6.u64;
  const u64 r7 = ctx.r7.u64, r8 = ctx.r8.u64, r9 = ctx.r9.u64, r10 = ctx.r10.u64;
  const u64 lr = ctx.lr;
  for (u32 index = 0; index < kPlayers; ++index) {
    requested[index] = next;
    TrySave(ctx, base, index, PlayerAt(base, index));
  }
  ctx.r3.u64 = r3;
  ctx.r4.u64 = r4;
  ctx.r5.u64 = r5;
  ctx.r6.u64 = r6;
  ctx.r7.u64 = r7;
  ctx.r8.u64 = r8;
  ctx.r9.u64 = r9;
  ctx.r10.u64 = r10;
  ctx.lr = lr;
  Original(ctx, base);
}

}  // namespace

DCC_HOOK_RAW(DCC_SET_NEXT_LEVEL) {
  SaveThenRun<DCC_IMP(DCC_SET_NEXT_LEVEL)>(ctx, base, "the next level");
}

DCC_HOOK_RAW(DCC_SET_REPLAY) {
  SaveThenRun<DCC_IMP(DCC_SET_REPLAY)>(ctx, base, "a replay");
}

DCC_HOOK_RAW(DCC_SET_TRACK) {
  SaveThenRun<DCC_IMP(DCC_SET_TRACK)>(ctx, base, "the chosen level");
}

// After the tick, which has seen any write that ended, a save that waited is tried again.
DCC_HOOK_RAW(DCC_PROFILE_TICK) {
  const u32 player = ctx.r3.u32 - kLayout.profile;
  DCC_IMP(DCC_PROFILE_TICK)(ctx, base);
  for (u32 index = 0; index < kPlayers; ++index) {
    if (requested[index].load() != nullptr && PlayerAt(base, index) == player) {
      const u64 result = ctx.r3.u64;
      TrySave(ctx, base, index, player);
      ctx.r3.u64 = result;
    }
  }
}

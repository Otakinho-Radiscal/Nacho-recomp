// nacho-recomp launcher: the screens, in the style of the Xbox 360's 2008
// dashboard (the "New Xbox Experience").
//
// Channels stacked from top to bottom (Play, Game files, Build, System), and
// in the one in front a row of tiles going back into the distance, the focused
// one at the front. Up and down change the channel, left and right the tile,
// A runs it, B goes back. What a tile does that takes a while (looking for
// packages, preparing, building) runs nacho_setup.py and shows its progress
// in a blade of the guide over the dashboard, as the console showed the guide.
//
// The player's avatar stands beside the Play channel's tiles, in 3D, as the
// dashboard put it on its home; the avatars screen shows any profile's, big,
// to turn round, look at closer and wave.

#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <imgui.h>

#include "avatar_view.h"
#include "guide_look.h"  // the guide's look, from src/ui
#include "json.h"
#include "runner.h"
#include "sounds.h"

union SDL_Event;
struct SDL_Process;
struct SDL_Window;

namespace nacho {

class App {
 public:
  App(SDL_Window* window, const dcc::ui::Fonts& fonts, Setup setup, std::string setup_error);
  ~App();

  // A key or a controller's button; a folder or package dropped on the window.
  void OnEvent(const SDL_Event& event);
  // Looks for the packages the port uses in |path| (UTF-8), as "Look in a
  // folder" does.
  void LookIn(const std::string& path);
  // One frame: what the commands said, the mouse, then the drawing.
  void Frame();
  bool quit() const { return quit_; }

 private:
  enum ChannelId { kPlay, kFiles, kBuild, kSystem, kChannelCount };
  enum class Do { kNothing, kPlay, kBuild, kOpenFolder, kQuit, kSearch, kShowLog, kAvatars, kPrepare, kReport,
                kInstallCompiler, kCleanBuild, kResetSettings, kUpdate, kCheckUpdate, kOpenRelease,
                kRunInstaller };
  enum class Look { kAction, kGame, kStatus };
  enum class State { kNone, kReady, kMissing, kOptional };
  // The tiles that show the player's own pictures, when there are some, in
  // place of their pictogram.
  enum class Art { kNone, kProfiles, kAvatar, kGamerPictures };
  struct Tile {
    std::string title;
    std::string status;   // under the title
    std::string caption;  // under the row, for the focused tile
    Do action = Do::kNothing;
    dcc::ui::Pictogram pictogram = dcc::ui::Pictogram::kNone;
    Look look = Look::kStatus;
    State state = State::kNone;
    bool dim = false;  // can't be done yet
    Art art = Art::kNone;
  };
  struct Channel {
    std::string title;
    std::vector<Tile> tiles;
    int focus = 0;
    float scroll = 0.0f;  // the focus, easing
  };
  // A command running in front, with its progress, or what it found. When it
  // worked, A goes on to what comes next: Prepare after finding packages,
  // Build after preparing, Play after building.
  struct Dialog {
    std::string command;  // nacho_setup.py's: inspect, prepare, build
    std::string source;   // the file or folder inspect looked in
    std::string title;
    std::string step;
    float progress = -1.0f;  // none
    // How long it has taken (Now() when it started, and when it ended), and
    // how long nacho_setup.py thinks is left (seconds, at left_at), or -1.
    double started_at = 0.0, ended_at = -1.0;
    double left = -1.0, left_at = 0.0;
    std::vector<std::string> lines;
    std::string error;
    Json result;
    bool done = false;
    bool ok = false;
    Do next = Do::kNothing;
    // A profile was found: its gamertag, typed in (the package doesn't have it).
    bool asks_gamertag = false;
    std::string gamertag;
  };

  // An avatar drawn live, a frame at a time: its view, the texture its
  // frames go to, and how the last one came out.
  struct LiveAvatar {
    std::unique_ptr<AvatarView> view;
    dcc::ui::Texture texture;
    ImVec2 size{0, 0};       // of the last frame, in pixels
    float ground = 0.0f;     // where its feet are, from its top, in pixels
    double asked_at = -1.0;  // when the last frame was asked for
    bool waiting = false;    // for that frame
    double first_at = -1.0;  // when the first frame came, to fade it in
  };
  // An avatar item the game awards, as tools/prepare_avatar_awards.py left
  // it in avatar/awards/.
  struct AwardItem {
    std::array<uint8_t, 16> id{};
    std::string name;
    dcc::ui::Texture* icon = nullptr;  // in award_icons_
  };
  // The avatars screen: a profile's avatar, big, to turn, look at closer and
  // wave; LB and RB go through the profiles, Y tries on the items the game
  // gave the profile.
  struct AvatarScreen {
    std::vector<std::string> names;
    std::vector<std::filesystem::path> manifests;
    int index = 0;
    std::vector<AwardItem> awards;  // the profile's
    bool trying = false;
    double opened_at = 0.0, closed_at = -1.0;
    float yaw = -0.3f, spin = 0.0f;  // radians, and radians a second
    float zoom = 1.0f, zoom_to = 1.0f;
    double waved_at = -10.0;
    bool dragging = false;
    ImVec2 pressed_at{0, 0};
  };

  const char* T(const char* en) const;
  void Refresh();
  void Build();
  void LoadPictures();
  void LoadAvatar();
  void StartTask(const std::string& title, std::vector<std::string> args);
  // Build now's command: from scratch after an update (see nacho_setup.py's build_outdated).
  std::vector<std::string> BuildArgs() const;
  // The installer update downloaded, started on its own; the launcher closes for it.
  void RunInstaller(const std::string& installer);
  void TaskDone();
  void CloseDialog();
  void DialogNext();
  void Pump();

  // Input.
  void ChangeChannel(int dir);
  void ChangeTile(int dir);
  void Activate();
  void Back();
  void Repeat();
  void Mouse();
  void PickFolder();
  void Play();
  // The game, while it runs: when it closes with an error, a dialog says so.
  void WatchGame();
  // A command that failed, the game that closed with an error, or System's
  // "Report a problem": a file with the PC's details and the logs, and a new
  // issue on GitHub to attach it to.
  static bool CanReport(const Dialog& d);
  void ReportProblem();
  void WriteLauncherLog() const;
  void OpenAvatars();
  void CloseAvatars();
  void AvatarProfile(int dir);
  void ShowScreenAvatar();
  void TryOnAwards();
  void AvatarEvent(const SDL_Event& event);
  void AvatarInput();

  // Asks |live| for a frame of about |width| x |height| pixels, at most 30
  // a second (fewer when the window is in the background), and takes the
  // last one done. True once it has one to show.
  bool Animate(LiveAvatar& live, float width, float height, const AvatarView::Pose& pose);

  // Drawing, on a 1280 x 720 layout scaled to the window.
  float S(float v) const { return v * scale_; }
  ImVec2 P(float x, float y) const { return {origin_.x + x * scale_, origin_.y + y * scale_}; }
  ImU32 C(int r, int g, int b, float a = 1.0f) const { return dcc::ui::Rgba(r, g, b, a * alpha_); }
  dcc::ui::Pen Pen() const { return {scale_, alpha_}; }
  void DrawBackdrop(ImDrawList* dl, ImVec2 size);
  void DrawHeader(ImDrawList* dl);
  void DrawChannels(ImDrawList* dl);
  void DrawTiles(ImDrawList* dl, Channel& channel, float shift, float fade);
  void DrawTile(ImDrawList* dl, const Tile& tile, ImVec2 a, ImVec2 b, float fade, bool focused);
  bool DrawArt(ImDrawList* dl, const Tile& tile, ImVec2 a, ImVec2 b, float k);
  void DrawHomeAvatar(ImDrawList* dl, float shift, float fade);
  void DrawAvatar(ImDrawList* dl, LiveAvatar& live, ImVec2 a, ImVec2 b, float fade, float zoom);
  void DrawAvatarScreen(ImDrawList* dl);
  void DrawLegend(ImDrawList* dl);
  void DrawDialog(ImDrawList* dl, ImVec2 size);
  std::string DialogClock(const Dialog& d) const;
  void Hint(ImDrawList* dl, float* x, float y, char button, const char* text, bool on_light);

  SDL_Window* window_;
  const dcc::ui::Fonts& fonts_;
  Setup setup_;
  std::string setup_error_;
  std::unique_ptr<Sounds> sounds_;
  bool portuguese_ = false;
  bool quit_ = false;

  // What the script says about the folder and the compiler.
  std::unique_ptr<Run> status_run_, toolchain_run_;
  Json status_, toolchain_;
  // Whether there is a newer release, asked once when the launcher opens (and
  // again from its tile when GitHub didn't answer).
  std::unique_ptr<Run> update_run_;
  Json update_;
  bool update_failed_ = false;
  std::vector<std::string> log_;  // everything every command said

  // The command in front, and its dialog.
  std::unique_ptr<Run> task_;
  std::unique_ptr<Dialog> dialog_;
  // The game the launcher started, while it runs.
  SDL_Process* game_ = nullptr;

  Channel channels_[kChannelCount];
  int channel_ = kPlay;
  float channel_scroll_ = 0.0f;  // the channel, easing

  // The game's picture and the player's, for the Play tile and the corner.
  std::unique_ptr<dcc::ui::Texture> game_picture_, player_picture_, player_avatar_;
  std::string game_picture_path_, player_dir_;
  // The profiles' pictures and some of the console's gamer pictures, for
  // their tiles.
  std::vector<std::unique_ptr<dcc::ui::Texture>> profile_pictures_, gamerpics_;
  std::string profiles_seen_;
  int gamerpics_seen_ = -1;

  // The player's avatar beside the Play channel, from this manifest, and
  // where it stands for the mouse; the avatars screen, while it is open.
  std::filesystem::path avatar_pack_;
  std::vector<uint8_t> home_manifest_;
  LiveAvatar home_avatar_, screen_avatar_;
  double home_waved_at_ = -10.0;
  ImVec4 home_rect_{0, 0, 0, 0};
  std::unique_ptr<AvatarScreen> avatars_;
  // The awarded items: taken out of the title update once, when they aren't
  // yet; their icons, by asset ID.
  std::unique_ptr<Run> awards_run_;
  bool awards_asked_ = false;
  int awards_seen_ = -1;
  std::map<std::string, std::unique_ptr<dcc::ui::Texture>> award_icons_;

  // The folder dialog answers on a thread of its own.
  std::mutex picked_mutex_;
  std::string picked_;

  // Held directions repeat.
  int held_x_ = 0, held_y_ = 0;
  double next_repeat_ = 0.0;
  ImVec2 last_mouse_{-1, -1};

  // Layout and animation.
  double opened_at_ = 0.0;
  float scale_ = 1.0f, alpha_ = 1.0f;
  ImVec2 origin_{0, 0};
  std::vector<std::pair<int, ImVec4>> tile_rects_, channel_rects_;
  // Where each button of the legend and the dialog is drawn, to click.
  std::vector<std::pair<char, ImVec4>> hint_rects_;
  size_t dialog_hints_ = 0;  // where the dialog's start in it
};

}  // namespace nacho

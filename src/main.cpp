// nacho-recomp — Doritos Crash Course, recompiled with ReXGlue

#include <algorithm>
#include <filesystem>
#include <format>
#include <string>

#include <rex/apu/audio_system.h>
#include <rex/app/title_app.h>
#include <rex/hid/input_system.h>
#include <rex/kernel/kernel_settings.h>
#include <rex/kernel/title_paths.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/path_settings.h>
#include <rex/string/text.h>
#include <rex/xam/achievement_manager.h>
#include <rex/xam/content_manager.h>

#include "avatar/avatar_awards.h"
#include "avatar/ui/avatar_editor.h"
#include "dcc_init.h"
#include "guide/guide.h"
#include "profile/profile_picker.h"
#include "profile/profile_store.h"
#include "ui/game_pad.h"
#include "xam/xam_ui_exports.h"

class DccApp : public rex::app::TitleApp {
 public:
  DccApp() : TitleApp("dcc", kPPCImageConfig) {}

  // "Who's playing?": signs the chosen profile in as player 1. False when the
  // app is closing.
  bool ChooseProfile() {
    auto& settings = GetTitleRuntime().GetKernelSettings();
    auto profile = dcc::PickProfile(GetUI(), GetInput(), settings.user_language.Get(),
                                    [this] { return RunFrame(); });
    if (!profile) {
      return false;
    }
    if (!settings.profile_name.Set(profile->gamertag) ||
        !settings.profile_xuid.Set(dcc::FormatXuid(profile->xuid))) {
      REXLOG_WARN("Profiles: kernel.profile_name/xuid are locked, the game sees the default "
                  "profile");
    }
    REXLOG_INFO("Profiles: '{}' ({}) signs in", profile->gamertag,
                dcc::FormatXuid(profile->xuid));
    return true;
  }

  // The full game's license. An Arcade title reads its licenses with
  // XamContentGetLicenseMask, and without bit 0 (the full version) it is a
  // trial. Doritos Crash Course is free, so a console reports the full
  // version; ReXGlue reports no licenses by default. --kernel.license_mask
  // still wins.
  void UseFullVersionLicense() {
    auto& license = GetTitleRuntime().GetKernelSettings().license_mask;
    if (auto set = license.Set(rex::SettingLayer::kTitle, 1u); !set) {
      // Normal when --kernel.license_mask or the config file sets it.
      REXLOG_DEBUG("License: kernel.license_mask keeps its value, {}", set.error().message);
    }
  }

  // The title update's other files (patch.pak, AvatarAwards) are mounted as
  // update:. tools/apply_title_update.py puts them in update/ next to the
  // game's folder; --title.update_root names another folder.
  void FindTitleUpdateFiles() {
    auto& paths = GetTitleRuntime().GetTitlePaths();
    if (!DCC_TITLE_UPDATE || !paths.update_root.Get().empty()) {
      return;  // the original game never reads update:, and a set update_root wins
    }
    const std::filesystem::path update = NextToGameFolder("update");
    std::error_code ec;
    if (!update.empty() && std::filesystem::is_directory(update, ec)) {
      if (paths.update_root.Set(update)) {
        REXLOG_INFO("Title update: files from {}", rex::string::PathToUTF8(update));
      }
    } else {
      REXLOG_WARN("Title update: there is no update folder next to the game's, so the game "
                  "runs without patch.pak (tools/apply_title_update.py writes it)");
    }
  }

 private:
  // A folder beside title.game_root (assets/ -> update/, dlc/).
  std::filesystem::path NextToGameFolder(std::string_view name) {
    const std::filesystem::path game_root = GetTitleRuntime().GetTitlePaths().game_root.Get();
    if (game_root.empty()) {
      return {};
    }
    std::error_code ec;
    std::filesystem::path root = std::filesystem::absolute(game_root, ec).lexically_normal();
    if (!root.has_filename()) {
      root = root.parent_path();  // "assets/"
    }
    return root.parent_path() / name;
  }

  // DLC packages (City Lights) copied into dlc/ next to the game's folder are
  // installed the first time the game starts with them, into the content
  // folder a console would keep them in. The package files can go after that.
  void InstallDlc(rex::kernel::TitleRuntime& title) {
    auto& content = title.GetContentManager();
    const std::filesystem::path dir = NextToGameFolder("dlc");
    std::error_code ec;
    if (!dir.empty() && std::filesystem::is_directory(dir, ec)) {
      const auto installed = content.ListInstalledPackages();
      for (std::filesystem::recursive_directory_iterator it(dir, ec), end; !ec && it != end;
           it.increment(ec)) {
        if (!it->is_regular_file(ec)) {
          continue;
        }
        const std::filesystem::path& package = it->path();
        const std::string name = rex::string::PathToUTF8(package.filename());
        if (std::ranges::any_of(installed, [&](const rex::xam::InstalledPackage& p) {
              return p.data.GetFileName() == name;
            })) {
          continue;
        }
        auto info = content.InspectPackage(package);
        if (!info) {
          continue;  // not a content package
        }
        if (info->title_id != title.GetTitleID()) {
          REXLOG_WARN("DLC: {} is for title {:08X}, not this game", name, info->title_id);
          continue;
        }
        if (auto done = content.InstallContent(package); done) {
          REXLOG_INFO("DLC: installed '{}' ({})",
                      rex::string::ToUTF8(done->GetDisplayName()), name);
        } else {
          REXLOG_WARN("DLC: {} is not installed, {}", name, done.error().message);
        }
      }
      if (!DCC_TITLE_UPDATE) {
        REXLOG_INFO("DLC: the original game doesn't load DLC; apply the title update to play it");
      }
    }

    // The game takes City Lights as bought only when XContentCreate reports a
    // license mask of exactly 1 (the check at 0x8298A0BC in the title update);
    // with anything else the DLC courses are a timed demo that asks you to buy
    // them. The package doesn't say whether it was bought (its licenses list
    // every bit for any console, and ReXGlue reports them all, 0xFFFFFFFF),
    // so the installed packages report the bit a purchase grants.
    for (const rex::xam::InstalledPackage& p : content.ListInstalledPackages()) {
      if (p.data.content_type != rex::kernel::XContentType::kMarketplaceContent) {
        continue;
      }
      if (auto written = content.WriteContentHeaderFile(0, p.data, 1); !written) {
        REXLOG_WARN("DLC: the license of {} is not set, {}", p.data.GetFileName(),
                    written.error().message);
      }
    }
  }

 protected:
  rex::Result<void> OnInit() override {
    // F6 (or Back + Y on the controller) opens the avatar editor.
    dcc::RegisterAvatarEditor(GetUI(), GetInput(), GetTitleRuntime());
    // The Guide button (or F1) opens the guide. The pad reports the button to
    // the port, which keeps it from the game as a console does.
    if (auto set = GetInput().GetSettings().guide_button.Set(rex::SettingLayer::kTitle, true);
        !set) {
      REXLOG_DEBUG("Guide: hid.guide_button keeps its value, {}", set.error().message);
    }
    dcc::guide::Register(GetUI(), [this] { RequestShutdown(); });
    // The guide shows the controller's battery.
    dcc::pad::SetInput(&GetInput());
    // The game's "Achievements" button opens the guide's achievements.
    dcc::SetXamUISystem(GetUI());
    return rex::Ok();
  }

  // The guide lets go of the game before TitleApp::OnStop unloads it (its
  // achievement listener would run on a manager that is gone).
  void OnStop() override {
    dcc::guide::Detach();
    TitleApp::OnStop();
  }

  // The game exited by itself: it is unloaded before it starts again.
  void OnTitleExit(rex::kernel::TitleExitReason reason) override {
    dcc::guide::Release();
    TitleApp::OnTitleExit(reason);
  }

  rex::Result<void> OnTitleLaunch(rex::kernel::TitleRuntime& title) override {
    InstallDlc(title);
    // The avatar items the title update awards come in its AvatarAwards package.
    if (DCC_TITLE_UPDATE) {
      const std::filesystem::path update = title.GetTitlePaths().update_root.Get();
      dcc::avatar_awards::Load(update.empty() ? update : update / "AvatarAwards",
                               title.GetTitleID());
    }
    if (const dcc::Profile* profile = dcc::ActiveProfile()) {
      // The first profile to play takes what the game kept before there were
      // profiles (the default "User": progress, achievements, saves).
      const std::filesystem::path user_root = std::filesystem::absolute(REX_PATHS().user_root.Get());
      dcc::ClaimDefaultProfileData(*profile, user_root);
      // Each profile keeps its own achievements.
      const auto path = user_root / "achievements" /
                        dcc::FormatXuid(profile->xuid) / "58410A71.toml";
      // Achievements earned on the console (tools/import_profile.py) come in
      // the first time the profile signs in.
      std::error_code ec;
      const auto imported = profile->dir / "achievements.toml";
      if (!std::filesystem::exists(path, ec) && std::filesystem::exists(imported, ec)) {
        std::filesystem::create_directories(path.parent_path(), ec);
        std::filesystem::copy_file(imported, path, ec);
      }
      auto& achievements = title.GetAchievementManager();
      achievements.SetUnlockSavePath(path);
      achievements.LoadUnlockState();
      // The picker's picture of the avatar, drawn once the game runs.
      dcc::RefreshProfilePictureSoon();
    }
    // The guide's achievements, pop-ups and sounds.
    dcc::guide::Attach(title, GetAudio());
    return rex::Ok();
  }
};

int DccMain(DccApp& app, const rex::CLIArgList& args) {
  if (app.Init(args) && app.ChooseProfile()) {
    app.UseFullVersionLicense();
    app.FindTitleUpdateFiles();
    if (app.LaunchTitle()) {
      app.Run();
    }
  }
  return app.Shutdown();
}

REX_TITLE_APP_MAIN(DccApp, DccMain)

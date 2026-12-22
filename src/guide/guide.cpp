// nacho-recomp: the guide (see guide.h).
//
// Drawn with ImGui shapes in the spirit of the 2008 dashboard's guide: a
// slate panel with the blade's name on its spine, the other blades as
// cards stacked on either side, the clock and the player's picture above,
// the controller's buttons below. No console artwork or fonts are used;
// the look is redrawn from scratch.

#include "guide.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <format>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <tuple>
#include <utility>
#include <vector>

#include <imgui.h>
#include <imgui_internal.h>

#include <rex/apu/audio_system.h>
#include <rex/filesystem/file_system_factory.h>
#include <rex/filesystem/xdbf.h>
#include <rex/hid/pad.h>
#include <rex/kernel/module.h>
#include <rex/kernel/object/module_object.h>
#include <rex/kernel/object/notification_broadcaster.h>
#include <rex/kernel/object/object_table.h>
#include <rex/kernel/title_runtime.h>
#include <rex/logging/log_category.h>
#include <rex/module.h>
#include <rex/path_settings.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/string/text.h>
#include <rex/title.h>
#include <rex/ui/style.h>
#include <rex/ui/ui_system.h>
#include <rex/utility.h>
#include <rex/xam/achievement_manager.h>
#include <rex/xam/content_manager.h>

#include "../avatar/avatar_awards.h"
#include "../avatar/avatar_profile.h"
#include "../avatar/xe_compat.h"
#include "../profile/gamer_picture.h"
#include "../profile/profile_store.h"
#include "../ui/game_pad.h"
#include "../ui/guide_look.h"
#include "../ui/keyboard.h"
#include "../profile/leaderboards.h"
#include "../profile/local_players.h"
#include "../ui/ui_common.h"
#include "guide_sounds.h"

namespace dcc::guide {
namespace {

using dcc::sounds::Play;
using dcc::sounds::Sound;
using dcc::ui::Fonts;
using dcc::ui::Texture;

double Now() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

float Ease(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

// --- Text ----------------------------------------------------------------------

bool portuguese = false;

const char* T(const char* en) {
  if (!portuguese) {
    return en;
  }
  static const std::unordered_map<std::string_view, const char*> kPt = {
      {"Resume game", "Continuar jogo"},
      {"Achievements", "Conquistas"},
      {"Avatar editor", "Editor de avatar"},
      {"Quit game", "Sair do jogo"},
      {"About", "Sobre"},
      {"Video", "V\xC3\xAD" "deo"},
      {"Settings", "Configura\xC3\xA7\xC3\xB5" "es"},
      {"Full screen", "Tela cheia"},
      {"Vertical sync", "Sincronia vertical"},
      {"Aspect ratio", "Propor\xC3\xA7\xC3\xA3o da tela"},
      {"Screen", "Tela"},
      {"Controls", "Controles"},
      {"Keyboard", "Teclado"},
      {"Players", "Jogadores"},
      {"Leaderboards", "Placares"},
      {"USA", "EUA"},
      {"Europe", "Europa"},
      {"Japan", "Jap\xC3\xA3o"},
      {"Level {}", "Fase {}"},
      {"No times", "Sem tempos"},
      {"you: #{}", "voc\xC3\xAA: #{}"},
      {"Nobody has finished this level yet.", "Ningu\xC3\xA9m terminou esta fase ainda."},
      {"The best times of your profiles, from their saved progress. A shows a level's. The DLC's levels and Hard Japan don't show here yet.",
       "Os melhores tempos dos seus perfis, do progresso salvo deles. A mostra os de uma fase. As fases da DLC e o Hard Japan ainda n\xC3\xA3o aparecem aqui."},
      {"Player {}", "Jogador {}"},
      {"Who plays as player {}?", "Quem joga como jogador {}?"},
      {"New player", "Novo jogador"},
      {"Sign out", "Sair"},
      {"Nobody", "Ningu\xC3\xA9m"},
      {"Who plays as this player in local multiplayer: a profile of yours, or a new one. Their avatar and saves are their own; the achievements stay player 1's.",
       "Quem joga como esse jogador no multiplayer local: um perfil seu, ou um novo. O avatar e os saves s\xC3\xA3o dele; as conquistas ficam com o jogador 1."},
      {"Plays as this profile: its avatar, and its saves apart from the others'.",
       "Joga com esse perfil: o avatar dele, e os saves separados dos outros."},
      {"Player 2", "Jogador 2"},
      {"Player 3", "Jogador 3"},
      {"Player 4", "Jogador 4"},
      {"Player 1 shares with the first controller. Player 2 to 4 is a player of its own, for local multiplayer with fewer controllers.",
       "O jogador 1 divide com o primeiro controle. Do 2 ao 4 \xC3\xA9 um jogador pr\xC3\xB3prio, para o multiplayer local com menos controles."},
      {"Keyboard as controller", "Teclado como controle"},
      {"Plays with the keys below; a controller still works alongside. The game doesn't use the mouse, but its buttons can be keys here.",
       "Joga com as teclas abaixo; um controle continua funcionando junto. O jogo n\xC3\xA3o usa o mouse, mas os bot\xC3\xB5" "es dele podem virar teclas aqui."},
      {"Reset keys", "Restaurar teclas"},
      {"Press a key", "Aperte uma tecla"},
      {"None", "Nenhuma"},
      {"Buttons", "Bot\xC3\xB5" "es"},
      {"A (jump)", "A (pular)"},
      {"RT (run)", "RT (correr)"},
      {"Start (pause)", "Start (pausar)"},
      {"Left stick press", "Apertar o anal\xC3\xB3gico esquerdo"},
      {"Right stick press", "Apertar o anal\xC3\xB3gico direito"},
      {"Left stick", "Anal\xC3\xB3gico esquerdo"},
      {"Right stick", "Anal\xC3\xB3gico direito"},
      {"D-pad", "Direcional"},
      {"Up", "Cima"},
      {"Down", "Baixo"},
      {"Down (crouch)", "Baixo (agachar)"},
      {"Left", "Esquerda"},
      {"Right", "Direita"},
      {"Press the key, or the mouse button, for this button. Esc cancels.",
       "Aperte a tecla, ou o bot\xC3\xA3o do mouse, para esse bot\xC3\xA3o. Esc cancela."},
      {"A or Enter, then the new key: it takes the place of these, and leaves any other button that had it.",
       "A ou Enter, e depois a tecla nova: ela fica no lugar destas, e sai de qualquer outro bot\xC3\xA3o que a tinha."},
      {"Puts back the port's keys: WASD or the arrows move, Space jumps, Shift runs, Esc pauses.",
       "Volta as teclas do port: WASD ou as setas andam, Espa\xC3\xA7o pula, Shift corre, Esc pausa."},
      {"Full screen mode", "Modo de tela cheia"},
      {"Borderless", "Sem bordas"},
      {"Exclusive", "Exclusiva"},
      {"Resolution", "Resolu\xC3\xA7\xC3\xA3o"},
      {"Automatic", "Autom\xC3\xA1tica"},
      {"Quality", "Qualidade"},
      {"Render resolution", "Resolu\xC3\xA7\xC3\xA3o de renderiza\xC3\xA7\xC3\xA3o"},
      {"1x (original)", "1x (original)"},
      {"Anti-aliasing", "Anti-aliasing"},
      {"FXAA (strong)", "FXAA (forte)"},
      {"Texture filtering", "Filtro de texturas"},
      {"The game's", "O do jogo"},
      {"Performance", "Desempenho"},
      {"Render path", "Modo de renderiza\xC3\xA7\xC3\xA3o"},
      {"Auto", "Autom\xC3\xA1tico"},
      {"Fast", "R\xC3\xA1pido"},
      {"Accurate", "Preciso"},
      {"Graphics API", "API gr\xC3\xA1" "fica"},
      {"Off plays in a window you can resize and move.",
       "Desligado, o jogo roda numa janela que d\xC3\xA1 para redimensionar e mover."},
      {"Exclusive takes the screen to the resolution below; borderless keeps the desktop's and switches windows faster.",
       "A exclusiva muda a tela para a resolu\xC3\xA7\xC3\xA3o abaixo; a sem bordas mant\xC3\xA9m a da \xC3\xA1rea de trabalho e troca de janela mais r\xC3\xA1pido."},
      {"The window's size, or the screen's in exclusive full screen. The game still draws at Render resolution.",
       "O tamanho da janela, ou o da tela na tela cheia exclusiva. O jogo continua desenhando na Resolu\xC3\xA7\xC3\xA3o de renderiza\xC3\xA7\xC3\xA3o."},
      {"The shape the window keeps when you resize it.",
       "O formato que a janela mant\xC3\xA9m quando voc\xC3\xAA a redimensiona."},
      {"Draws the game at 2, 3 or 4 times the console's resolution: sharper, and much heavier on the graphics card. Applies when the game starts again.",
       "Desenha o jogo em 2, 3 ou 4 vezes a resolu\xC3\xA7\xC3\xA3o do console: mais n\xC3\xADtido, e bem mais pesado para a placa de v\xC3\xAD" "deo. Vale quando o jogo abrir de novo."},
      {"Smooths jagged edges after the game draws a frame. Applies when the game starts again.",
       "Suaviza os serrilhados depois que o jogo desenha cada quadro. Vale quando o jogo abrir de novo."},
      {"Anisotropic filtering: keeps the track sharp into the distance. The game's is what the console drew.",
       "Filtro anisotr\xC3\xB3pico: deixa a pista n\xC3\xADtida at\xC3\xA9 l\xC3\xA1 longe. O do jogo \xC3\xA9 o que o console desenhava."},
      {"Waits for the screen before showing a frame, so nothing tears. The game runs at 60 fps either way.",
       "Espera a tela antes de mostrar cada quadro, para a imagem n\xC3\xA3o rasgar. O jogo roda a 60 fps de qualquer jeito."},
      {"Fast uses the graphics card's own render targets: try it on integrated graphics (Intel). Applies when the game starts again.",
       "O r\xC3\xA1pido usa os render targets da pr\xC3\xB3pria placa de v\xC3\xAD" "deo: experimente em v\xC3\xAD" "deo integrado (Intel). Vale quando o jogo abrir de novo."},
      {"Automatic is Direct3D 12. If the game doesn't start after a change, use Reset game settings in the launcher. Applies when the game starts again.",
       "A autom\xC3\xA1tica \xC3\xA9 Direct3D 12. Se o jogo n\xC3\xA3o abrir depois de mudar, use Restaurar ajustes no launcher. Vale quando o jogo abrir de novo."},
      {"Stretch", "Esticar"},
      {"On", "Ligado"},
      {"Off", "Desligado"},
      {"Volume", "Volume"},
      {"Mute in the background", "Mudo em segundo plano"},
      {"Vibration", "Vibra\xC3\xA7\xC3\xA3o"},
      {"Guide sounds", "Sons do guia"},
      {"after a restart", "ao reiniciar"},
      {"Select", "Selecionar"},
      {"Back", "Voltar"},
      {"Change", "Mudar"},
      {"Quit Doritos Crash Course?", "Sair do Doritos Crash Course?"},
      {"The progress is saved after every race.",
       "O progresso \xC3\xA9 salvo depois de cada corrida."},
      {"Quit", "Sair"},
      {"Cancel", "Cancelar"},
      {"Achievement unlocked", "Conquista desbloqueada"},
      {"Avatar award unlocked", "Pr\xC3\xAAmio de avatar desbloqueado"},
      {"Avatar awards", "Pr\xC3\xAAmios de avatar"},
      {"Awarded", "Recebido"},
      {"Not awarded", "N\xC3\xA3o recebido"},
      {"Unlocked", "Desbloqueada"},
      {"Locked", "Bloqueada"},
      {"Unlocked on {}", "Desbloqueada em {}"},
      {"Secret achievement", "Conquista secreta"},
      {"Keep playing to unlock this achievement.",
       "Continue jogando para desbloquear esta conquista."},
      {"Award an avatar item to the player.", "D\xC3\xA1 um item de avatar ao jogador."},
      {"{} of {} unlocked", "{} de {} desbloqueadas"},
      {"Port build", "Vers\xC3\xA3o do port"},
      {"Game", "Jogo"},
      {"Title update 1 (0.0.1.2)", "Title update 1 (0.0.1.2)"},
      {"Title update 2 (0.0.2.2)", "Title update 2 (0.0.2.2)"},
      {"Original release", "Vers\xC3\xA3o original"},
      {"City Lights (DLC)", "City Lights (DLC)"},
      {"Installed", "Instalado"},
      {"Not installed", "N\xC3\xA3o instalado"},
      {"Console sounds", "Sons do console"},
      {"Not found", "N\xC3\xA3o encontrados"},
      {"Avatar parts", "Pe\xC3\xA7" "as de avatar"},
      {"Found", "Encontradas"},
      {"Missing", "N\xC3\xA3o encontradas"},
      {"Profile", "Perfil"},
      {"Shortcuts", "Atalhos"},
      {"Guide", "Guia"},
      {"Guide button or F1", "Bot\xC3\xA3o Guide ou F1"},
      {"Back + Y or F6", "Back + Y ou F6"},
      {"Advanced settings", "Configura\xC3\xA7\xC3\xB5" "es avan\xC3\xA7" "adas"},
      {"Made with", "Feito com"},
      {"recompiler and runtime", "recompilador e runtime"},
      {"avatar editor and avatars", "editor e avatares"},
      {"LZX decoder", "decodificador LZX"},
      {"Player 1", "Jogador 1"},
      {"Gamer picture", "Imagem do jogador"},
      {"Gamer pictures", "Imagens do jogador"},
      {"Gamer picture unlocked", "Imagem do jogador desbloqueada"},
      {"Console pictures", "Imagens do console"},
      {"Your avatar", "Seu avatar"},
      {"In use", "Em uso"},
      {"Keep playing to unlock this picture.", "Continue jogando para desbloquear esta imagem."},
      {"Run tools/prepare_gamerpics.py for the console's pictures.",
       "Rode o tools/prepare_gamerpics.py para ter as imagens do console."},
  };
  auto it = kPt.find(en);
  return it == kPt.end() ? en : it->second;
}

template <typename... Args>
std::string Tf(const char* en, Args&&... args) {
  return std::vformat(T(en), std::make_format_args(args...));
}

// --- The settings the guide changes --------------------------------------------

class GuideSettings final : public rex::SettingOwner {
 public:
  GuideSettings() : SettingOwner("guide") {}

  REX_SETTING(bool, sounds, true,
              "Play the console's guide sounds (sounds/, from tools/prepare_sounds.py)");
};

struct Choice {
  const char* text;  // shown, through T
  const char* value; // the setting's text
};

struct Option {
  const char* label;
  std::array<const char*, 2> names;  // the second, when set, takes the same value
  std::vector<Choice> choices;
  const char* help = nullptr;        // under the panel while the option is focused, through T
};

// A title between options: no setting.
Option Section(const char* label) { return {label, {nullptr, nullptr}, {}}; }

const std::vector<Choice> kOnOff = {{"On", "true"}, {"Off", "false"}};

const std::vector<Option>& VideoOptions() {
  static const std::vector<Option> options = {
      Section("Screen"),
      {"Full screen", {"ui.fullscreen", nullptr}, kOnOff,
       "Off plays in a window you can resize and move."},
      {"Full screen mode",
       {"ui.fullscreen_exclusive", nullptr},
       {{"Borderless", "false"}, {"Exclusive", "true"}},
       "Exclusive takes the screen to the resolution below; borderless keeps the desktop's and "
       "switches windows faster."},
      {"Resolution",
       {"ui.resolution", nullptr},
       {{"Automatic", ""},
        {"1280x720", "1280x720"},
        {"1600x900", "1600x900"},
        {"1920x1080", "1920x1080"},
        {"2560x1440", "2560x1440"},
        {"3840x2160", "3840x2160"}},
       "The window's size, or the screen's in exclusive full screen. The game still draws at "
       "Render resolution."},
      {"Aspect ratio",
       {"ui.aspect_ratio", nullptr},
       {{"Stretch", "stretch"}, {"4:3", "4:3"}, {"16:9", "16:9"}, {"16:10", "16:10"},
        {"21:9", "21:9"}},
       "The shape the window keeps when you resize it."},
      Section("Quality"),
      {"Render resolution",
       {"gpu.resolution_scale_x", "gpu.resolution_scale_y"},
       {{"1x (original)", "1"}, {"2x", "2"}, {"3x", "3"}, {"4x", "4"}},
       "Draws the game at 2, 3 or 4 times the console's resolution: sharper, and much heavier on "
       "the graphics card. Applies when the game starts again."},
      {"Anti-aliasing",
       {"gpu.xenos.swap_post_effect", nullptr},
       {{"Off", "none"}, {"FXAA", "fxaa"}, {"FXAA (strong)", "fxaa_extreme"}},
       "Smooths jagged edges after the game draws a frame. Applies when the game starts again."},
      {"Texture filtering",
       {"gpu.anisotropic_override", nullptr},
       {{"The game's", "-1"},
        {"Off", "0"},
        {"2x", "2"},
        {"4x", "3"},
        {"8x", "4"},
        {"16x", "5"}},
       "Anisotropic filtering: keeps the track sharp into the distance. The game's is what the "
       "console drew."},
      {"Vertical sync", {"gpu.vsync", nullptr}, kOnOff,
       "Waits for the screen before showing a frame, so nothing tears. The game runs at 60 fps "
       "either way."},
      Section("Performance"),
      {"Render path",
       {"video.render_path", nullptr},
       {{"Auto", "auto"}, {"Fast", "fast"}, {"Accurate", "accurate"}},
       "Fast uses the graphics card's own render targets: try it on integrated graphics (Intel). "
       "Applies when the game starts again."},
#ifdef _WIN32
      {"Graphics API",
       {"video.graphics_api", nullptr},
       {{"Automatic", "auto"}, {"Direct3D 12", "d3d12"}, {"Vulkan", "vulkan"}},
       "Automatic is Direct3D 12. If the game doesn't start after a change, use Reset game "
       "settings in the launcher. Applies when the game starts again."},
#endif
  };
  return options;
}

const std::vector<Option>& SystemOptions() {
  static const std::vector<Option> options = {
      {"Volume",
       {"apu.gain", nullptr},
       {{"0%", "0"},
        {"10%", "0.1"},
        {"20%", "0.2"},
        {"30%", "0.3"},
        {"40%", "0.4"},
        {"50%", "0.5"},
        {"60%", "0.6"},
        {"70%", "0.7"},
        {"80%", "0.8"},
        {"90%", "0.9"},
        {"100%", "1"}}},
      {"Mute in the background", {"apu.mute_unfocused", nullptr}, kOnOff},
      {"Vibration", {"hid.vibration", nullptr}, kOnOff},
      {"Guide sounds", {"guide.sounds", nullptr}, kOnOff},
  };
  return options;
}

const std::vector<Option>& ControlsOptions() {
  static const std::vector<Option> options = {
      {"Keyboard as controller", {"hid.mnk_mode", nullptr}, kOnOff,
       "Plays with the keys below; a controller still works alongside. The game doesn't use the "
       "mouse, but its buttons can be keys here."},
      {"Keyboard plays as",
       {"hid.mnk_user", nullptr},
       {{"Player 1", "0"}, {"Player 2", "1"}, {"Player 3", "2"}, {"Player 4", "3"}},
       "Player 1 shares with the first controller. Player 2 to 4 is a player of its own, for local "
       "multiplayer with fewer controllers."},
  };
  return options;
}

// The keys of each button of player 1's controller, in the Controls blade: a
// row without a setting is a title. What the game does with a button is said
// where it's known.
struct KeyRow {
  const char* setting;
  const char* label;
};

const std::vector<KeyRow>& KeyRows() {
  static const std::vector<KeyRow> rows = {
      {nullptr, "Buttons"},
      {"hid.keybind_a", "A (jump)"},
      {"hid.keybind_b", "B"},
      {"hid.keybind_x", "X"},
      {"hid.keybind_y", "Y"},
      {"hid.keybind_left_shoulder", "LB"},
      {"hid.keybind_right_shoulder", "RB"},
      {"hid.keybind_left_trigger", "LT"},
      {"hid.keybind_right_trigger", "RT (run)"},
      {"hid.keybind_start", "Start (pause)"},
      {"hid.keybind_back", "Back"},
      {"hid.keybind_lstick_press", "Left stick press"},
      {"hid.keybind_rstick_press", "Right stick press"},
      {nullptr, "Left stick"},
      {"hid.keybind_lstick_up", "Up"},
      {"hid.keybind_lstick_down", "Down (crouch)"},
      {"hid.keybind_lstick_left", "Left"},
      {"hid.keybind_lstick_right", "Right"},
      {nullptr, "D-pad"},
      {"hid.keybind_dpad_up", "Up"},
      {"hid.keybind_dpad_down", "Down"},
      {"hid.keybind_dpad_left", "Left"},
      {"hid.keybind_dpad_right", "Right"},
      {nullptr, "Right stick"},
      {"hid.keybind_rstick_up", "Up"},
      {"hid.keybind_rstick_down", "Down"},
      {"hid.keybind_rstick_left", "Left"},
      {"hid.keybind_rstick_right", "Right"},
  };
  return rows;
}

rex::SettingBase* FindSetting(const char* name) {
  if (!name) {
    return nullptr;
  }
  auto found = REX_SETTINGS().Find(name);
  return found ? *found : nullptr;
}

bool SameValue(const std::string& a, const char* b) {
  if (a == b) {
    return true;
  }
  char* end_a = nullptr;
  char* end_b = nullptr;
  const double x = std::strtod(a.c_str(), &end_a);
  const double y = std::strtod(b, &end_b);
  return end_a && *end_a == '\0' && end_a != a.c_str() && end_b && *end_b == '\0' &&
         end_b != b && std::fabs(x - y) < 1e-6;
}

// The choice the setting holds, or -1.
int CurrentChoice(const Option& option, std::string* raw) {
  rex::SettingBase* setting = FindSetting(option.names[0]);
  if (!setting) {
    return -1;
  }
  const std::string text = setting->GetText();
  if (raw) {
    *raw = text;
  }
  for (size_t i = 0; i < option.choices.size(); ++i) {
    if (SameValue(text, option.choices[i].value)) {
      return int(i);
    }
  }
  return -1;
}

bool RestartPending(const Option& option) {
  for (const char* name : option.names) {
    if (rex::SettingBase* setting = FindSetting(name); setting && setting->IsRestartPending()) {
      return true;
    }
  }
  return false;
}

// Moves the option |step| choices on, keeps it in the config file. False when
// the value can't change (the command line or the code holds it).
bool StepOption(const Option& option, int step) {
  const int count = int(option.choices.size());
  const int now = CurrentChoice(option, nullptr);
  const int next = now < 0 ? 0 : std::clamp(now + step, 0, count - 1);
  if (next == now) {
    return false;
  }
  const char* value = option.choices[size_t(next)].value;
  for (const char* name : option.names) {
    rex::SettingBase* setting = FindSetting(name);
    if (!name || !setting) {
      continue;
    }
    if (auto set = setting->SetText(rex::SettingLayer::kRuntime, value); !set) {
      REXLOG_WARN("Guide: {} doesn't change, {}", name, set.error().message);
      return false;
    }
  }
  if (CurrentChoice(option, nullptr) != next) {
    REXLOG_INFO("Guide: {} keeps the value the command line gives it", option.names[0]);
    return false;
  }
  const std::filesystem::path config = REX_PATHS().config_file.Get();
  if (auto saved = REX_SETTINGS().Save(config); !saved) {
    REXLOG_WARN("Guide: the settings are not saved to {}, {}", rex::string::PathToUTF8(config),
                saved.error().message);
  }
  return true;
}

// --- Achievement icons -----------------------------------------------------------

// Calls |use| with the game's title data (its XDBF resource), when it has one.
template <typename F>
void WithTitleData(rex::kernel::TitleRuntime& title, F&& use) {
  auto exe = title.GetModuleRegistry().GetExecutable();
  auto* factory = REX_INTERFACE(rex::filesystem::IFileSystemFactory);
  if (!exe || !factory) {
    return;
  }
  auto module = title.GetObjectTable().Get<rex::kernel::ILoadedModule>(*exe);
  if (!module) {
    return;
  }
  u32 data = 0, size = 0;
  // X_STATUS: success is 0 and up.
  if (int32_t(module->GetSection(std::format("{:08X}", title.GetTitleID()), &data, &size)) < 0 ||
      !data || !size) {
    return;
  }
  const uint8_t* bytes = xe::guest_address_space().TranslateVirtual<uint8_t*>(data);
  auto db = factory->OpenXDBF(bytes, size);
  if (!db || !db->IsValid()) {
    return;
  }
  use(*db);
}

// A picture of the game's title data: an achievement's icon (its image ID),
// or a gamer picture (0x20000 and up).
std::vector<uint8_t> AchievementIconPng(rex::kernel::TitleRuntime& title, uint32_t image_id) {
  std::vector<uint8_t> png;
  WithTitleData(title, [&](const auto& db) {
    const rex::filesystem::XDBFBlock block =
        db.GetEntry(rex::filesystem::XDBFSection::kImage, image_id);
    if (block && block.size) {
      png.assign(block.buffer, block.buffer + block.size);
    }
  });
  return png;
}

// Pictures made on demand from PNG bytes; made and dropped in a Draw.
class IconCache {
 public:
  void Clear() { textures_.clear(); }

  Texture* Get(const std::string& key, const std::vector<uint8_t>& png) {
    auto it = textures_.find(key);
    if (it != textures_.end()) {
      return it->second.get();
    }
    std::unique_ptr<Texture> texture;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (!png.empty() && dcc::ui::DecodePng(png.data(), png.size(), &w, &h, &rgba)) {
      texture = std::make_unique<Texture>();
      texture->Set(w, h, rgba.data());
    }
    return (textures_[key] = std::move(texture)).get();
  }

 private:
  std::map<std::string, std::unique_ptr<Texture>> textures_;
};

std::string FormatDate(uint64_t filetime) {
  if (!filetime) {
    return {};
  }
  // FILETIME: 100 ns since 1601.
  const int64_t seconds = int64_t(filetime / 10000000ULL) - 11644473600LL;
  const std::time_t t = std::time_t(seconds);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char text[32];
  std::strftime(text, sizeof(text), portuguese ? "%d/%m/%Y" : "%m/%d/%Y", &tm);
  return text;
}

std::string Clock() {
  const std::time_t t = std::time(nullptr);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char text[16];
  std::strftime(text, sizeof(text), portuguese ? "%H:%M" : "%I:%M %p", &tm);
  std::string s = text;
  if (!portuguese && s.size() > 1 && s[0] == '0') {
    s.erase(0, 1);
  }
  return s;
}

// --- Shared state --------------------------------------------------------------

class Toast;

// What a pop-up tells: an achievement unlocked, an avatar award given, or a
// gamer picture given.
struct Notice {
  enum class Kind { kAchievement, kAvatarAward, kGamerPicture };
  Kind kind = Kind::kAchievement;
  rex::Achievement achievement;
  std::string name;          // the avatar award's, the game's for a gamer picture
  std::vector<uint8_t> png;  // the avatar award's picture
  uint32_t image_id = 0;     // a gamer picture's, in the game's title data
};

struct Shared {
  rex::ui::IUISystem* ui = nullptr;
  rex::kernel::TitleRuntime* title = nullptr;
  std::function<void()> quit;
  std::unique_ptr<GuideSettings> settings;
  rex::ScopeGuard unlock_listener;
  Toast* toast = nullptr;  // owned by the UI system
  std::mutex pending_mutex;
  std::vector<Notice> pending;  // pop-ups that came before the toast
  std::atomic<bool> want_achievements{false};
  std::atomic<int> want_signin{-1};            // the player to sign in when it opens
  std::atomic<bool> signin_from_game{false};   // the game asked for it (XamShowSigninUI)
  std::atomic<bool> close_requested{false};
  std::atomic<bool> told_game{false};  // XN_SYS_UI is up
  int guide_frame = -100;              // the ImGui frame the guide last drew
};

Shared& G() {
  static Shared shared;
  return shared;
}

// XN_SYS_UI: the game pauses and holds its input while the system UI is up.
void TellGame(bool up) {
  Shared& g = G();
  if (g.told_game.exchange(up) == up || !g.title) {
    return;
  }
  g.title->GetNotificationBroadcaster().BroadcastNotification(0x00000009, up ? 1 : 0);
}

// --- Drawing helpers: the guide's look, shared with the launcher -----------------

using dcc::ui::ButtonGlyph;
using dcc::ui::DrawPictogram;
using dcc::ui::GradientRect;
using dcc::ui::Pictogram;
using dcc::ui::Rgba;
using dcc::ui::VerticalText;

// --- The guide -------------------------------------------------------------------

enum BladeId {
  kAbout,
  kAchievementsBlade,
  kLeaderboards,
  kHome,
  kPlayers,
  kVideo,
  kControls,
  kSystem,
  kBladeCount
};

enum class Do {
  kNothing,
  kResume,
  kShowAchievements,
  kShowAwards,
  kShowLeaderboards,
  kShowSettings,
  kAvatarEditor,
  kShowPictures,
  kQuit,
  kVideoOption,
  kSystemOption,
  kControlsOption,
  kKeyBinding,
  kResetKeys,
  kPlayerSlot,     // a player of local multiplayer: who plays as them
  kSignInProfile,  // signs in with a profile (index into signin_choices_)
  kSignInNew,      // signs in with a new profile ("Player N")
  kSignOut,
  kAchievement,
  kAward,
  kLeaderboardLevel,  // a level of the leaderboards: its times
};

// A row whose value left and right change.
bool IsOption(Do action) {
  return action == Do::kVideoOption || action == Do::kSystemOption ||
         action == Do::kControlsOption;
}

// The little white pictures at the right of a row, as the guide had for its
// friends, messages and the disc tray.

struct Row {
  std::string label;
  std::string value;
  Do action = Do::kNothing;
  int index = -1;           // the option, achievement or award
  bool header = false;      // a title, not focusable
  bool dim = false;         // locked, not awarded
  std::string icon;         // key of a picture in the icon cache
  Pictogram pictogram = Pictogram::kNone;
};



struct Blade {
  std::string title;
  std::vector<Row> rows;
  int focus = 0;
  int first = 0;  // the first row shown
};

struct AchievementView {
  rex::Achievement info;
  bool unlocked = false;
  uint64_t unlock_time = 0;
};

constexpr int kVisibleRows = 7;

class Guide final : public rex::ui::DialogBase {
 public:
  explicit Guide(const Fonts& fonts) : fonts_(fonts) {}

  bool NeedsContinuousPaint() const override { return true; }
  bool WantsExclusiveInput() const override { return false; }

  void OnShow() override { start_ = true; }

  bool Draw(ImGuiIO& io) override {
    dcc::pad::MarkDrawn(dcc::pad::Screen::kGuide);
    G().guide_frame = ImGui::GetFrameCount();
    const double now = Now();
    if (start_) {
      start_ = false;
      Start(now);
    }
    if (G().want_achievements.exchange(false)) {
      SwitchTo(kAchievementsBlade, false);
    }
    // Closed from outside, or the avatar editor (F6) came up over it.
    if (G().close_requested.exchange(false) ||
        (!closing_ && dcc::pad::OnScreen(dcc::pad::Screen::kAvatarEditor))) {
      Close(now);
    }
    if (closing_ && now - closed_at_ >= kCloseTime) {
      Finish();
      return false;
    }
    if (!closing_) {
      Tick(io, now);
    }
    Paint(io, now);
    return true;
  }

  void OnClose() override {}

 private:
  // The gamer pictures to pick from.
  struct PickerItem {
    std::string key;  // empty: the avatar's picture
    std::vector<uint8_t> png;
    bool locked = false;
  };
  struct PickerSection {
    std::string title;
    std::vector<PickerItem> items;
  };
  struct Picker {
    std::vector<PickerSection> sections;
    int section = 0, item = 0;  // the focus
    float scroll = 0.0f;        // how far down the grid is, in pixels
  };

  static constexpr double kOpenTime = 0.22;
  static constexpr double kCloseTime = 0.14;

  // --- Opening and closing ---------------------------------------------------

  void Start(double now) {
    Shared& g = G();
    portuguese = g.title && dcc::ui::UsePortuguese(uint32_t(g.title->GetUserLanguage()));
    opened_at_ = now;
    closing_ = false;
    after_close_ = nullptr;
    confirm_.reset();
    detail_ = -1;
    slide_ = 0.0f;
    pad_buttons_ = 0xFFFF;
    nav_held_ = 0;
    icons_.Clear();
    picture_.reset();
    if (const dcc::Profile* profile = dcc::ActiveProfile()) {
      dcc::ProfilePicture picture;
      if (dcc::LoadPicture(profile->dir, &picture)) {
        picture_ = std::make_unique<Texture>();
        picture_->Set(picture.width, picture.height, picture.rgba.data());
      }
    }
    picker_.reset();
    LoadChosenPicture();
    signin_user_ = g.want_signin.exchange(-1);
    signin_from_game_ = g.signin_from_game.exchange(false) && signin_user_ > 0;
    Build();
    const bool achievements = g.want_achievements.exchange(false);
    blade_ = signin_user_ > 0 ? kPlayers : achievements ? kAchievementsBlade : kHome;
    if (signin_user_ > 0) {
      blades_[kPlayers].focus = FirstFocusable(kPlayers);
    }
    blades_[kHome].focus = 0;
    bar_y_ = -1.0f;
    TellGame(true);
    Play(Sound::kGuideOpen);
  }

  void Close(double now, std::function<void()> then = nullptr) {
    if (closing_) {
      return;
    }
    closing_ = true;
    closed_at_ = now;
    after_close_ = std::move(then);
    Play(Sound::kGuideClose);
  }

  void Finish() {
    closing_ = false;
    icons_.Clear();
    picture_.reset();
    chosen_.reset();
    picker_.reset();
    TellGame(false);
    if (auto then = std::exchange(after_close_, nullptr)) {
      then();
    }
  }

  // --- The blades ---------------------------------------------------------------

  void Build() {
    Shared& g = G();
    achievements_.clear();
    if (g.title) {
      auto& manager = g.title->GetAchievementManager();
      for (const rex::Achievement& a : manager.ListAchievements()) {
        AchievementView view{a};
        view.unlocked = manager.IsUnlocked(a.id);
        view.unlock_time = manager.GetUnlockTime(a.id).value_or(0);
        achievements_.push_back(std::move(view));
      }
      // The most recent unlocks first, then the locked ones in the game's order.
      std::stable_sort(achievements_.begin(), achievements_.end(),
                       [](const AchievementView& a, const AchievementView& b) {
                         if (a.unlocked != b.unlocked) {
                           return a.unlocked;
                         }
                         return a.unlocked && a.unlock_time > b.unlock_time;
                       });
    }
    awards_ = dcc::avatar_awards::All();
    {
      std::error_code ec;
      board_ = dcc::leaderboards::Load(
          std::filesystem::absolute(REX_PATHS().user_root.Get(), ec));
    }

    const dcc::Profile* profile = dcc::ActiveProfile();
    gamertag_ = profile ? profile->gamertag : T("Player 1");

    blades_[kAbout].title = T("About");
    blades_[kAchievementsBlade].title = T("Achievements");
    blades_[kLeaderboards].title = T("Leaderboards");
    blades_[kHome].title = gamertag_;
    blades_[kVideo].title = T("Video");
    blades_[kControls].title = T("Controls");
    blades_[kPlayers].title = T("Players");
    capture_ = -1;
    blades_[kSystem].title = T("Settings");
    for (int i = 0; i < kBladeCount; ++i) {
      Refresh(i);
      blades_[i].focus = FirstFocusable(i);
      blades_[i].first = 0;
    }
  }

  // Fills a blade's rows with what they show now.
  void Refresh(int id) {
    Blade& blade = blades_[id];
    std::vector<Row>& rows = blade.rows;
    rows.clear();
    switch (id) {
      case kHome: {
        int unlocked = 0;
        for (const auto& a : achievements_) {
          unlocked += a.unlocked;
        }
        int awarded = 0;
        for (const auto* award : awards_) {
          awarded += dcc::avatar_awards::IsOwned(award->award);
        }
        auto add = [&](std::string label, std::string value, Do action, Pictogram pictogram) {
          Row row{std::move(label), std::move(value), action};
          row.pictogram = pictogram;
          rows.push_back(std::move(row));
        };
        add(T("Resume game"), "", Do::kResume, Pictogram::kPlay);
        add(T("Achievements"),
            achievements_.empty() ? "" : std::format("{}/{}", unlocked, achievements_.size()),
            Do::kShowAchievements, Pictogram::kTrophy);
        if (!awards_.empty()) {
          add(T("Avatar awards"), std::format("{}/{}", awarded, awards_.size()), Do::kShowAwards,
              Pictogram::kShirt);
        }
        add(T("Leaderboards"), "", Do::kShowLeaderboards, Pictogram::kPage);
        add(T("Gamer picture"), "", Do::kShowPictures, Pictogram::kPicture);
        add(T("Avatar editor"), "", Do::kAvatarEditor, Pictogram::kPerson);
        add(T("Settings"), "", Do::kShowSettings, Pictogram::kGear);
        add(T("Quit game"), "", Do::kQuit, Pictogram::kPower);
        break;
      }
      case kAchievementsBlade: {
        int unlocked = 0;
        uint32_t score = 0, total = 0;
        for (const auto& a : achievements_) {
          unlocked += a.unlocked;
          total += a.info.gamerscore;
          score += a.unlocked ? a.info.gamerscore : 0;
        }
        if (!achievements_.empty()) {
          Row summary;
          summary.label = Tf("{} of {} unlocked", unlocked, achievements_.size());
          summary.value = std::format("{}/{}G", score, total);
          summary.header = true;
          rows.push_back(summary);
        }
        for (size_t i = 0; i < achievements_.size(); ++i) {
          const AchievementView& a = achievements_[i];
          Row row;
          row.label = Secret(a) ? T("Secret achievement") : a.info.label;
          row.value = std::format("{}G", a.info.gamerscore);
          row.action = Do::kAchievement;
          row.index = int(i);
          row.dim = !a.unlocked;
          row.icon = Secret(a) ? "" : std::format("a{}", a.info.image_id);
          rows.push_back(std::move(row));
        }
        if (!awards_.empty()) {
          Row header;
          header.label = T("Avatar awards");
          header.header = true;
          rows.push_back(header);
          for (size_t i = 0; i < awards_.size(); ++i) {
            const bool owned = dcc::avatar_awards::IsOwned(awards_[i]->award);
            Row row;
            row.label = awards_[i]->name;
            row.value = owned ? T("Awarded") : "";
            row.action = Do::kAward;
            row.index = int(i);
            row.dim = !owned;
            row.icon = std::format("w{}", i);
            rows.push_back(std::move(row));
          }
        }
        break;
      }
      case kLeaderboards: {
        static constexpr const char* kRegions[] = {"USA", "Europe", "Japan"};
        const dcc::Profile* me = dcc::ActiveProfile();
        for (int level = 0; level < dcc::leaderboards::kLevels; ++level) {
          if (level % dcc::leaderboards::kLevelsPerRegion == 0) {
            Row header;
            header.label = T(kRegions[level / dcc::leaderboards::kLevelsPerRegion]);
            header.header = true;
            rows.push_back(std::move(header));
          }
          const auto& times = board_[size_t(level)];
          Row row;
          row.label = Tf("Level {}", level % dcc::leaderboards::kLevelsPerRegion + 1);
          if (!times.empty()) {
            // The fastest, and where the profile playing now stands when it isn't.
            row.value = std::format("{}  {}", times[0].gamertag,
                                    dcc::leaderboards::FormatTime(times[0].time_ms));
            if (me && times[0].xuid != me->xuid) {
              for (size_t i = 1; i < times.size(); ++i) {
                if (times[i].xuid == me->xuid) {
                  row.value = std::format("{}  ({})", row.value, Tf("you: #{}", i + 1));
                  break;
                }
              }
            }
          } else {
            row.value = T("No times");
            row.dim = true;
          }
          row.action = Do::kLeaderboardLevel;
          row.index = level;
          rows.push_back(std::move(row));
        }
        break;
      }
      case kVideo:
      case kSystem: {
        const auto& options = id == kVideo ? VideoOptions() : SystemOptions();
        for (size_t i = 0; i < options.size(); ++i) {
          if (!options[i].names[0]) {
            Row row;
            row.label = T(options[i].label);
            row.header = true;
            rows.push_back(std::move(row));
            continue;
          }
          if (!FindSetting(options[i].names[0])) {
            continue;  // its module isn't loaded (a driver of another platform)
          }
          std::string raw;
          const int choice = CurrentChoice(options[i], &raw);
          Row row;
          row.label = T(options[i].label);
          row.value = choice >= 0 ? T(options[i].choices[size_t(choice)].text) : raw;
          if (RestartPending(options[i])) {
            row.value = std::format("{} ({})", row.value, T("after a restart"));
          }
          row.action = id == kVideo ? Do::kVideoOption : Do::kSystemOption;
          row.index = int(i);
          rows.push_back(std::move(row));
        }
        break;
      }
      case kPlayers: {
        if (signin_user_ > 0) {
          rows.push_back({Tf("Who plays as player {}?", signin_user_ + 1), "", Do::kNothing, -1,
                          true});
          signin_choices_ = dcc::players::Available();
          for (size_t i = 0; i < signin_choices_.size(); ++i) {
            Row row{signin_choices_[i].gamertag, "", Do::kSignInProfile, int(i)};
            row.pictogram = Pictogram::kPerson;
            rows.push_back(std::move(row));
          }
          Row fresh{T("New player"),
                    Tf("Player {}", signin_user_ + 1), Do::kSignInNew, -1};
          fresh.pictogram = Pictogram::kPerson;
          rows.push_back(std::move(fresh));
          if (dcc::players::ProfileOf(uint32_t(signin_user_))) {
            Row out{T("Sign out"), "", Do::kSignOut, -1};
            out.pictogram = Pictogram::kPower;
            rows.push_back(std::move(out));
          }
          break;
        }
        for (uint32_t user = 0; user < dcc::players::kPlayers; ++user) {
          const std::optional<dcc::Profile> profile = dcc::players::ProfileOf(user);
          Row row{Tf("Player {}", user + 1),
                  profile ? profile->gamertag : user == 0 ? "" : T("Nobody"),
                  user == 0 ? Do::kNothing : Do::kPlayerSlot, int(user)};
          row.pictogram = Pictogram::kPerson;
          rows.push_back(std::move(row));
        }
        break;
      }
      case kControls: {
        const auto& options = ControlsOptions();
        rows.push_back({T("Keyboard"), "", Do::kNothing, -1, true});
        for (size_t i = 0; i < options.size(); ++i) {
          std::string raw;
          const int choice = CurrentChoice(options[i], &raw);
          Row row;
          row.label = T(options[i].label);
          row.value = choice >= 0 ? T(options[i].choices[size_t(choice)].text) : raw;
          row.action = Do::kControlsOption;
          row.index = int(i);
          rows.push_back(std::move(row));
        }
        Row reset;
        reset.label = T("Reset keys");
        reset.action = Do::kResetKeys;
        reset.pictogram = Pictogram::kRefresh;
        rows.push_back(std::move(reset));
        const auto& keys = KeyRows();
        for (size_t i = 0; i < keys.size(); ++i) {
          Row row;
          row.label = T(keys[i].label);
          if (!keys[i].setting) {
            row.header = true;
            rows.push_back(std::move(row));
            continue;
          }
          rex::SettingBase* setting = FindSetting(keys[i].setting);
          if (!setting) {
            continue;
          }
          row.value = capture_ == int(i) ? T("Press a key")
                                         : dcc::keyboard::Shown(setting->GetText(), portuguese);
          if (row.value.empty()) {
            row.value = T("None");
          }
          row.action = Do::kKeyBinding;
          row.index = int(i);
          rows.push_back(std::move(row));
        }
        break;
      }
      case kAbout: {
        Shared& g = G();
        auto info = [&](std::string label, std::string value) {
          rows.push_back({std::move(label), std::move(value)});
        };
        auto header = [&](std::string label) {
          Row row;
          row.label = std::move(label);
          row.header = true;
          rows.push_back(std::move(row));
        };
        info("nacho-recomp", std::format("{} {}", T("Port build"), __DATE__));
        info(T("Game"), DCC_TITLE_UPDATE == 2   ? T("Title update 2 (0.0.2.2)")
                        : DCC_TITLE_UPDATE == 1 ? T("Title update 1 (0.0.1.2)")
                                                : T("Original release"));
        bool dlc = false;
        if (g.title) {
          for (const auto& p : g.title->GetContentManager().ListInstalledPackages()) {
            dlc |= p.data.content_type == rex::kernel::XContentType::kMarketplaceContent;
          }
        }
        info(T("City Lights (DLC)"), dlc ? T("Installed") : T("Not installed"));
        const int found = dcc::sounds::Found();
        info(T("Console sounds"),
             found ? std::format("{}/{}", found, dcc::sounds::kTotal) : T("Not found"));
        const size_t pictures = dcc::gamerpic::ConsolePictures().size();
        info(T("Console pictures"), pictures ? std::to_string(pictures) : T("Missing"));
        std::error_code ec;
        info(T("Avatar parts"),
             std::filesystem::exists(dcc::AvatarPackPath(), ec) ? T("Found") : T("Missing"));
        if (const dcc::Profile* profile = dcc::ActiveProfile()) {
          info(T("Profile"), profile->gamertag);
        }
        header(T("Shortcuts"));
        info(T("Guide"), T("Guide button or F1"));
        info(T("Avatar editor"), T("Back + Y or F6"));
        info(T("Advanced settings"), "F4");
        header(T("Made with"));
        info("ReXGlue SDK", T("recompiler and runtime"));
        info("Kixenia", T("avatar editor and avatars"));
        info("libmspack", T("LZX decoder"));
        break;
      }
      default:
        break;
    }
    blade.focus = std::clamp(blade.focus, 0, std::max(0, int(rows.size()) - 1));
    if (!rows.empty() && rows[size_t(blade.focus)].header) {
      blade.focus = FirstFocusable(id);
    }
  }

  static bool Secret(const AchievementView& a) {
    // Without "show unachieved" a locked achievement keeps its name hidden.
    return !a.unlocked && !(a.info.flags & 0x8);
  }

  int FirstFocusable(int id) const {
    const auto& rows = blades_[id].rows;
    for (size_t i = 0; i < rows.size(); ++i) {
      if (!rows[i].header) {
        return int(i);
      }
    }
    return 0;
  }

  // --- Input --------------------------------------------------------------------

  void Tick(ImGuiIO& io, double now) {
    const float dt = std::clamp(io.DeltaTime, 0.0f, 0.1f);
    if (slide_ != 0.0f) {
      const float step = dt / 0.18f;
      slide_ = slide_ > 0 ? std::max(0.0f, slide_ - step) : std::min(0.0f, slide_ + step);
    }
    if (capture_ >= 0) {
      PollCapture(now);
      return;
    }
    PollPad(now);
    PollKeys();
    PollMouse(io);
  }

  // A key row waiting for its new key: the next key or mouse button, Esc or
  // the controller's B to leave it as it was.
  void PollCapture(double now) {
    const uint16_t buttons = dcc::pad::Read().buttons;
    const uint16_t pressed = buttons & ~pad_buttons_;
    pad_buttons_ = buttons;
    if (now - capture_at_ < 0.15) {
      return;  // the press that chose the row
    }
    const KeyRow& row = KeyRows()[size_t(capture_)];
    std::string key;
    bool cancel = ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                  (!dcc::keyboard::InUse() && (pressed & rex::hid::kPadB));
    if (!cancel) {
      key = dcc::keyboard::Pressed();
      if (key.empty()) {
        return;
      }
    }
    capture_ = -1;
    key_pressed_at_ = now;  // the key isn't also the pad's A or B
    if (!cancel && dcc::keyboard::Assign(row.setting, key)) {
      Play(Sound::kSelect);
    } else {
      Play(Sound::kBack);
    }
    Refresh(kControls);
  }

  void PollPad(double now) {
    // A key that is also the pad's button (the keyboard as a controller) is
    // taken as a key, in PollKeys.
    const dcc::pad::State pad = dcc::keyboard::InUse() ? dcc::pad::State{} : dcc::pad::ReadAny();
    uint16_t buttons = pad.buttons;
    constexpr int16_t kDeadZone = 16000;
    if (pad.thumb_ly > kDeadZone) buttons |= rex::hid::kPadDPadUp;
    if (pad.thumb_ly < -kDeadZone) buttons |= rex::hid::kPadDPadDown;
    if (pad.thumb_lx < -kDeadZone) buttons |= rex::hid::kPadDPadLeft;
    if (pad.thumb_lx > kDeadZone) buttons |= rex::hid::kPadDPadRight;
    constexpr uint16_t kDirections = rex::hid::kPadDPadUp | rex::hid::kPadDPadDown |
                                     rex::hid::kPadDPadLeft | rex::hid::kPadDPadRight;
    // Held when the guide opened (the Guide button itself): not a press.
    if (pad_buttons_ == 0xFFFF) {
      pad_buttons_ = buttons;
      nav_held_ = buttons & kDirections;
      nav_repeat_at_ = now + 1e9;
      return;
    }
    const uint16_t pressed = buttons & ~pad_buttons_;
    pad_buttons_ = buttons;
    const uint16_t held = buttons & kDirections;
    uint16_t move = 0;
    bool repeat = false;
    if (!held) {
      nav_held_ = 0;
    } else if (held != nav_held_) {
      nav_held_ = held;
      nav_repeat_at_ = now + 0.4;
      move = held;
    } else if (now >= nav_repeat_at_) {
      nav_repeat_at_ = now + 0.11;
      move = held;
      repeat = true;
    }
    if (move & rex::hid::kPadDPadUp) Move(-1);
    if (move & rex::hid::kPadDPadDown) Move(1);
    if (move & rex::hid::kPadDPadLeft) Side(-1, repeat);
    if (move & rex::hid::kPadDPadRight) Side(1, repeat);
    if (pressed & rex::hid::kPadLeftShoulder) SwitchTo(blade_ - 1, true);
    if (pressed & rex::hid::kPadRightShoulder) SwitchTo(blade_ + 1, true);
    const bool after_key = now - key_pressed_at_ < 0.15;
    if (pressed & rex::hid::kPadGuide) {
      Close(Now());
    } else if ((pressed & rex::hid::kPadA) && !after_key) {
      Activate();
    } else if ((pressed & rex::hid::kPadB) && !after_key) {
      Back();
    } else if ((pressed & rex::hid::kPadY) && !confirm_ && detail_ < 0 && !picker_) {
      AskQuit();
    }
  }

  void AskQuit() {
    Play(Sound::kSelect);
    confirm_ = Confirm{};
  }

  void PollKeys() {
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) Move(-1);
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) Move(1);
    // A held arrow repeats, but only its first press flips the blade.
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
      Side(-1, !ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false));
    }
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
      Side(1, !ImGui::IsKeyPressed(ImGuiKey_RightArrow, false));
    }
    const bool shift = ImGui::GetIO().KeyShift;
    if (ImGui::IsKeyPressed(ImGuiKey_PageUp, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false) ||
        (shift && ImGui::IsKeyPressed(ImGuiKey_Tab, false))) {
      SwitchTo(blade_ - 1, true);
    } else if (ImGui::IsKeyPressed(ImGuiKey_PageDown, false) ||
               ImGui::IsKeyPressed(ImGuiKey_E, false) ||
               ImGui::IsKeyPressed(ImGuiKey_Tab, false)) {
      SwitchTo(blade_ + 1, true);
    }
    // With the keyboard as a pad (hid.mnk_mode) a key can also be A or B: the
    // pad's press is taken when the pad shows it, else the key's, once.
    const uint16_t pad = dcc::pad::Read().buttons;
    if ((ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
         ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
         ImGui::IsKeyPressed(ImGuiKey_Space, false)) &&
        !(pad & rex::hid::kPadA)) {
      key_pressed_at_ = Now();
      Activate();
    } else if ((ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
                ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) &&
               !(pad & rex::hid::kPadB)) {
      key_pressed_at_ = Now();
      Back();
    }
  }

  void PollMouse(ImGuiIO& io) {
    const ImVec2 m = io.MousePos;
    if (m.x < 0 || m.y < 0) {
      return;
    }
    const bool moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0;
    if (confirm_) {
      for (int i = 0; i < 2; ++i) {
        const ImVec4& r = confirm_rects_[size_t(i)];
        if (m.x >= r.x && m.x < r.z && m.y >= r.y && m.y < r.w) {
          if (moved && confirm_->focus != i) {
            confirm_->focus = i;
            Play(Sound::kFocus);
          }
          if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            Activate();
          }
        }
      }
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        Back();
      }
      return;
    }
    for (const auto& [id, r] : card_rects_) {
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && m.x >= r.x && m.x < r.z &&
          m.y >= r.y && m.y < r.w) {
        SwitchTo(id, true);
        return;
      }
    }
    if (picker_) {
      const bool inside = m.x >= picker_view_.x && m.x < picker_view_.z && m.y >= picker_view_.y &&
                          m.y < picker_view_.w;
      for (const auto& [section, item, r] : tile_rects_) {
        if (!inside || m.x < r.x || m.x >= r.z || m.y < r.y || m.y >= r.w) {
          continue;
        }
        if (moved && (picker_->section != section || picker_->item != item)) {
          picker_->section = section;
          picker_->item = item;
          Play(Sound::kFocus);
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
          picker_->section = section;
          picker_->item = item;
          Activate();
          return;
        }
      }
      if (io.MouseWheel != 0) {
        PickerMove(io.MouseWheel > 0 ? -1 : 1);
      }
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
        Back();
      }
      return;
    }
    if (detail_ < 0) {
      Blade& blade = blades_[blade_];
      for (const auto& [index, r] : row_rects_) {
        if (m.x < r.x || m.x >= r.z || m.y < r.y || m.y >= r.w ||
            blade.rows[size_t(index)].header) {
          continue;
        }
        if (moved && blade.focus != index) {
          blade.focus = index;
          Play(Sound::kFocus);
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
          Activate();
        }
      }
      if (io.MouseWheel != 0) {
        Scroll(io.MouseWheel > 0 ? -1 : 1);
      }
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      Back();
    }
  }

  // Up and down: the next row that can be focused.
  void Move(int dir) {
    if (confirm_) {
      const int next = std::clamp(confirm_->focus + dir, 0, 1);
      if (next != confirm_->focus) {
        confirm_->focus = next;
        Play(Sound::kFocus);
      }
      return;
    }
    if (picker_) {
      PickerMove(dir);
      return;
    }
    Blade& blade = blades_[blade_];
    if (detail_ >= 0) {
      // Through the achievements and awards, one at a time.
      int at = detail_;
      do {
        at += dir;
      } while (at >= 0 && at < int(blade.rows.size()) && blade.rows[size_t(at)].header);
      if (at >= 0 && at < int(blade.rows.size())) {
        detail_ = at;
        blade.focus = at;
        Play(Sound::kFocus);
      }
      return;
    }
    int at = blade.focus;
    do {
      at += dir;
    } while (at >= 0 && at < int(blade.rows.size()) && blade.rows[size_t(at)].header);
    if (at < 0 || at >= int(blade.rows.size())) {
      return;
    }
    blade.focus = at;
    Play(Sound::kFocus);
  }

  void Scroll(int dir) {
    Blade& blade = blades_[blade_];
    const int max_first = std::max(0, int(blade.rows.size()) - kVisibleRows);
    blade.first = std::clamp(blade.first + dir, 0, max_first);
    if (blade.focus < blade.first) {
      Move(1);
    } else if (blade.focus >= blade.first + kVisibleRows) {
      Move(-1);
    }
  }

  // Left and right: change the option focused, or flip to the next blade.
  void Side(int dir, bool repeating) {
    if (confirm_) {
      Move(dir);
      return;
    }
    if (picker_) {
      PickerSide(dir);
      return;
    }
    if (detail_ < 0 && ChangeOption(dir)) {
      return;
    }
    if (!repeating) {
      SwitchTo(blade_ + dir, true);
    }
  }

  const Option* FocusedOption() const {
    const Blade& blade = blades_[blade_];
    if (blade.rows.empty()) {
      return nullptr;
    }
    const Row& row = blade.rows[size_t(blade.focus)];
    if (row.action == Do::kVideoOption) {
      return &VideoOptions()[size_t(row.index)];
    }
    if (row.action == Do::kSystemOption) {
      return &SystemOptions()[size_t(row.index)];
    }
    if (row.action == Do::kControlsOption) {
      return &ControlsOptions()[size_t(row.index)];
    }
    return nullptr;
  }

  // What the focused row does, under the buttons, through T.
  const char* FocusedHelp() const {
    if (detail_ >= 0 || picker_) {
      return nullptr;
    }
    if (capture_ >= 0) {
      return "Press the key, or the mouse button, for this button. Esc cancels.";
    }
    if (const Option* option = FocusedOption()) {
      return option->help;
    }
    const Blade& blade = blades_[blade_];
    if (blade.rows.empty()) {
      return nullptr;
    }
    switch (blade.rows[size_t(blade.focus)].action) {
      case Do::kKeyBinding:
        return "A or Enter, then the new key: it takes the place of these, and leaves any other "
               "button that had it.";
      case Do::kResetKeys:
        return "Puts back the port's keys: WASD or the arrows move, Space jumps, Shift runs, Esc "
               "pauses.";
      case Do::kPlayerSlot:
        return "Who plays as this player in local multiplayer: a profile of yours, or a new one. "
               "Their avatar and saves are their own; the achievements stay player 1's.";
      case Do::kSignInProfile:
      case Do::kSignInNew:
        return "Plays as this profile: its avatar, and its saves apart from the others'.";
      case Do::kLeaderboardLevel:
      case Do::kShowLeaderboards:
        return "The best times of your profiles, from their saved progress. A shows a level's. "
               "The DLC's levels and Hard Japan don't show here yet.";
      default:
        return nullptr;
    }
  }

  // True when the focused row is an option (changed or not).
  bool ChangeOption(int dir) {
    const Option* option = FocusedOption();
    if (!option) {
      return false;
    }
    if (StepOption(*option, dir)) {
      if (option->names[0] == std::string_view("guide.sounds") && G().settings) {
        dcc::sounds::SetEnabled(G().settings->sounds.Get());
      }
      Play(Sound::kFocus);
      Refresh(blade_);
    } else {
      Play(Sound::kInactiveFocus);
    }
    return true;
  }

  void SwitchTo(int id, bool sound) {
    if (confirm_) {
      return;
    }
    if (id < 0 || id >= kBladeCount) {
      return;
    }
    if (id == blade_) {
      return;
    }
    slide_ = id > blade_ ? 1.0f : -1.0f;
    blade_ = id;
    detail_ = -1;
    picker_.reset();
    bar_y_ = -1.0f;
    Refresh(id);
    if (sound) {
      Play(Sound(int(Sound::kBladeSwitch1) + id % 4));
    }
  }

  void Activate() {
    if (confirm_) {
      const bool yes = confirm_->focus == 0;
      confirm_.reset();
      if (yes) {
        Play(Sound::kSelect);
        Close(Now(), [] {
          if (G().quit) {
            G().quit();
          }
        });
      } else {
        Play(Sound::kBack);
      }
      return;
    }
    if (picker_) {
      ChoosePicture();
      return;
    }
    Blade& blade = blades_[blade_];
    if (blade.rows.empty()) {
      return;
    }
    if (detail_ >= 0) {
      Play(Sound::kInactiveSelect);
      return;
    }
    const Row& row = blade.rows[size_t(blade.focus)];
    switch (row.action) {
      case Do::kResume:
        Close(Now());
        break;
      case Do::kShowAchievements:
        SwitchTo(kAchievementsBlade, true);
        break;
      case Do::kShowAwards: {
        SwitchTo(kAchievementsBlade, true);
        // Focus the first award, under its title.
        Blade& awards = blades_[kAchievementsBlade];
        for (size_t i = 0; i < awards.rows.size(); ++i) {
          if (awards.rows[i].action == Do::kAward) {
            awards.focus = int(i);
            awards.first = std::max(0, int(i) - 1);
            break;
          }
        }
        break;
      }
      case Do::kShowSettings:
        SwitchTo(kSystem, true);
        break;
      case Do::kShowLeaderboards:
        SwitchTo(kLeaderboards, true);
        break;
      case Do::kAvatarEditor:
        Play(Sound::kSelect);
        Close(Now(), [] {
          if (G().ui) {
            G().ui->PostTask([] { G().ui->ShowOverlay("avatar", true); });
          }
        });
        break;
      case Do::kShowPictures:
        OpenPicker();
        break;
      case Do::kQuit:
        AskQuit();
        break;
      case Do::kVideoOption:
      case Do::kSystemOption:
      case Do::kControlsOption:
        ChangeOption(1);
        break;
      case Do::kKeyBinding:
        capture_ = blade.rows[size_t(blade.focus)].index;
        capture_at_ = Now();
        Play(Sound::kSelect);
        Refresh(kControls);
        break;
      case Do::kResetKeys:
        dcc::keyboard::ResetAll();
        Play(Sound::kSelect);
        Refresh(kControls);
        break;
      case Do::kPlayerSlot:
        signin_user_ = blade.rows[size_t(blade.focus)].index;
        Play(Sound::kSelect);
        Refresh(kPlayers);
        blades_[kPlayers].focus = FirstFocusable(kPlayers);
        break;
      case Do::kSignInProfile: {
        const int index = blade.rows[size_t(blade.focus)].index;
        if (index >= 0 && size_t(index) < signin_choices_.size()) {
          SignedIn(dcc::players::SignIn(uint32_t(signin_user_), signin_choices_[size_t(index)]));
        }
        break;
      }
      case Do::kSignInNew: {
        std::string error;
        const std::optional<dcc::Profile> profile =
            dcc::players::NewPlayerProfile(uint32_t(signin_user_), portuguese, &error);
        if (!profile) {
          REXLOG_WARN("Players: no profile for player {}: {}", signin_user_ + 1, error);
        }
        SignedIn(profile && dcc::players::SignIn(uint32_t(signin_user_), *profile));
        break;
      }
      case Do::kSignOut:
        dcc::players::SignOut(uint32_t(signin_user_));
        SignedIn(true);
        break;
      case Do::kAchievement:
      case Do::kAward:
      case Do::kLeaderboardLevel:
        detail_ = blade.focus;
        Play(Sound::kBladeOpen);
        break;
      default:
        Play(Sound::kInactiveSelect);
        break;
    }
  }

  void Back() {
    if (confirm_) {
      confirm_.reset();
      Play(Sound::kBack);
      return;
    }
    if (detail_ >= 0) {
      detail_ = -1;
      Play(Sound::kBack);
      return;
    }
    if (picker_) {
      picker_.reset();
      Play(Sound::kBack);
      return;
    }
    if (blade_ == kPlayers && signin_user_ > 0 && !signin_from_game_) {
      signin_user_ = -1;
      Play(Sound::kBack);
      Refresh(kPlayers);
      return;
    }
    Close(Now());
  }

  // After a player's sign-in (or sign-out): the guide goes back to the game
  // when the game asked for it, to the list of players otherwise.
  void SignedIn(bool done) {
    Play(done ? Sound::kSelect : Sound::kBack);
    if (signin_from_game_) {
      Close(Now());
      return;
    }
    signin_user_ = -1;
    Refresh(kPlayers);
  }

  // --- The gamer pictures ---------------------------------------------------------

  // The profile's gamer picture, for the frame above the panel.
  void LoadChosenPicture() {
    chosen_.reset();
    chosen_key_.clear();
    dcc::gamerpic::Picture picture;
    if (!dcc::gamerpic::LoadChosen(dcc::gamerpic::ActiveDir(), &picture)) {
      return;
    }
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (dcc::ui::DecodePng(picture.png.data(), picture.png.size(), &w, &h, &rgba)) {
      chosen_ = std::make_unique<Texture>();
      chosen_->Set(w, h, rgba.data());
      chosen_key_ = picture.key;
    }
  }

  // The pictures to pick from: the avatar's and the console's, then the
  // game's, locked until the game gives them.
  void OpenPicker() {
    Picker picker;
    PickerSection mine;
    mine.title = T("Gamer pictures");
    mine.items.push_back({});  // the avatar's
    for (const dcc::gamerpic::Picture& p : dcc::gamerpic::ConsolePictures()) {
      mine.items.push_back({p.key, p.png, false});
    }
    picker.sections.push_back(std::move(mine));
    if (G().title) {
      const auto owned = dcc::gamerpic::Awarded(dcc::gamerpic::ActiveDir());
      const uint32_t title_id = G().title->GetTitleID();
      PickerSection game;
      game.title = "Doritos Crash Course";
      WithTitleData(*G().title, [&](const auto& db) {
        // A gamer picture is image 0x2xxxx (64x64), with 0x1xxxx (32x32).
        for (uint32_t id = 1; id < 0x100; ++id) {
          const rex::filesystem::XDBFBlock block =
              db.GetEntry(rex::filesystem::XDBFSection::kImage, 0x20000u | id);
          if (!block || !block.size) {
            continue;
          }
          PickerItem item;
          item.key = dcc::gamerpic::Key(title_id, id);
          item.png.assign(block.buffer, block.buffer + block.size);
          item.locked = std::find(owned.begin(), owned.end(), item.key) == owned.end();
          game.items.push_back(std::move(item));
        }
      });
      if (!game.items.empty()) {
        picker.sections.push_back(std::move(game));
      }
    }
    // Start on the picture in use.
    for (size_t sec = 0; sec < picker.sections.size(); ++sec) {
      for (size_t i = 0; i < picker.sections[sec].items.size(); ++i) {
        if (picker.sections[sec].items[i].key == chosen_key_) {
          picker.section = int(sec);
          picker.item = int(i);
        }
      }
    }
    picker_ = std::move(picker);
    Play(Sound::kBladeOpen);
  }

  void ChoosePicture() {
    const PickerItem& item = picker_->sections[size_t(picker_->section)].items[size_t(picker_->item)];
    if (item.locked) {
      Play(Sound::kInactiveSelect);
      return;
    }
    if (!dcc::gamerpic::Choose(dcc::gamerpic::ActiveDir(), {item.key, item.png})) {
      Play(Sound::kInactiveSelect);
      return;
    }
    LoadChosenPicture();
    Play(Sound::kSelect);
    picker_.reset();
    Refresh(kHome);
  }

  void PickerFocus(int section, int item) {
    if (section == picker_->section && item == picker_->item) {
      return;
    }
    picker_->section = section;
    picker_->item = item;
    Play(Sound::kFocus);
  }

  // Up and down: the same column in the row above or below, into the next
  // section when the rows end.
  void PickerMove(int dir) {
    const Picker& p = *picker_;
    const int cols = std::max(1, picker_cols_);
    const int count = int(p.sections[size_t(p.section)].items.size());
    const int col = p.item % cols;
    const int row = p.item / cols;
    if (dir > 0) {
      if (p.item + cols < count) {
        PickerFocus(p.section, p.item + cols);
      } else if ((row + 1) * cols < count) {
        PickerFocus(p.section, count - 1);  // a short last row
      } else if (p.section + 1 < int(p.sections.size())) {
        const int next = int(p.sections[size_t(p.section + 1)].items.size());
        PickerFocus(p.section + 1, std::min(col, next - 1));
      }
    } else {
      if (row > 0) {
        PickerFocus(p.section, p.item - cols);
      } else if (p.section > 0) {
        const int prev = int(p.sections[size_t(p.section - 1)].items.size());
        PickerFocus(p.section - 1, std::min((prev - 1) / cols * cols + col, prev - 1));
      }
    }
  }

  // Left and right: the next picture, on into the next section.
  void PickerSide(int dir) {
    const Picker& p = *picker_;
    int section = p.section, item = p.item + dir;
    if (item < 0) {
      if (section == 0) {
        return;
      }
      --section;
      item = int(p.sections[size_t(section)].items.size()) - 1;
    } else if (item >= int(p.sections[size_t(section)].items.size())) {
      if (section + 1 >= int(p.sections.size())) {
        return;
      }
      ++section;
      item = 0;
    }
    PickerFocus(section, item);
  }

  // --- Painting -----------------------------------------------------------------

  float S(float v) const { return v * scale_; }

  ImU32 C(int r, int g, int b, float a = 1.0f) const { return Rgba(r, g, b, a * alpha_); }

  dcc::ui::Pen Pen() const { return {scale_, alpha_}; }

  void Paint(ImGuiIO& io, double now) {
    const ImVec2 size = io.DisplaySize;
    float open = Ease(float((now - opened_at_) / kOpenTime));
    if (closing_) {
      open = std::min(open, 1.0f - Ease(float((now - closed_at_) / kCloseTime)));
    }
    alpha_ = open;
    scale_ = std::min(size.x / 1280.0f, size.y / 720.0f) * (0.96f + 0.04f * open);
    fan_ = open;

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size);
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##nacho_guide", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // The game behind, dimmed.
    dl->AddRectFilled({0, 0}, size, Rgba(0, 0, 0, 0.68f * alpha_));

    const ImVec2 c = {size.x / 2, size.y / 2};
    p0_ = {c.x - S(274), c.y - S(155)};
    p1_ = {c.x + S(274), c.y + S(159)};

    DrawCards(dl);
    DrawPanel(dl);
    DrawTopBar(dl);
    DrawLegend(dl);
    if (confirm_) {
      DrawConfirm(dl, c);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
  }

  // The other blades, as pages fanned out behind the panel on both sides:
  // each one further back is a little shorter and reaches further out.
  void DrawCards(ImDrawList* dl) {
    card_rects_.clear();
    const float w = S(39);
    auto card = [&](int id, int slot, bool left) {
      const float reach = w * float(slot + 1) * fan_;
      const float inset = S(7) + S(7) * float(slot) * fan_;
      const float outer = left ? p0_.x - reach : p1_.x + reach;
      const float inner = left ? outer + w + S(12) : outer - w - S(12);
      card_rects_.push_back({id, dcc::ui::DrawBladeCard(dl, Pen(), fonts_, outer, inner,
                                                        p0_.y + inset, p1_.y - inset, left,
                                                        blades_[id].title.c_str())});
    };
    // Farthest first, so the nearest lies on top.
    for (int id = 0; id < blade_; ++id) {
      card(id, blade_ - 1 - id, true);
    }
    for (int id = kBladeCount - 1; id > blade_; --id) {
      card(id, id - blade_ - 1, false);
    }
  }

  void DrawPanel(ImDrawList* dl) {
    // The slate blade, and on its spine the blade's name, read top to bottom,
    // under the ring of player 1's controller.
    const float spine = S(47);
    dcc::ui::DrawBladePanel(dl, Pen(), p0_, p1_, spine);
    const ImVec2 ring = {(p0_.x + S(1) + p0_.x + spine) / 2, p0_.y + S(22)};
    dcc::ui::DrawPlayerRing(dl, Pen(), ring, S(10), 0);
    const float slide_alpha = 1.0f - std::fabs(slide_) * 0.85f;
    VerticalText(dl, fonts_.Get(true), S(21), {ring.x, (p0_.y + S(44) + p1_.y) / 2},
                 C(206, 212, 220, slide_alpha), blades_[blade_].title.c_str());

    // The rows (or one achievement), slid in from the side after a flip.
    const float offset = slide_ * S(46);
    const ImVec2 list0 = {p0_.x + spine + S(14) + offset, p0_.y + S(14)};
    const ImVec2 list1 = {p1_.x - S(12) + offset, p1_.y - S(12)};
    dl->PushClipRect({p0_.x + spine + S(2), p0_.y + S(2)}, {p1_.x - S(2), p1_.y - S(2)}, true);
    const float content_alpha = alpha_ * slide_alpha;
    const float saved = alpha_;
    alpha_ = content_alpha;
    if (detail_ >= 0) {
      DrawDetail(dl, list0, list1);
    } else if (picker_) {
      DrawPicker(dl, list0, list1);
    } else {
      DrawRows(dl, list0, list1);
    }
    alpha_ = saved;
    dl->PopClipRect();
  }

  void DrawRows(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    row_rects_.clear();
    Blade& blade = blades_[blade_];
    const float h = S(40);
    const int count = int(blade.rows.size());
    // Keep the focus in view.
    if (blade.focus < blade.first) {
      blade.first = blade.focus;
      if (blade.first > 0 && blade.rows[size_t(blade.first - 1)].header) {
        --blade.first;
      }
    }
    if (blade.focus >= blade.first + kVisibleRows) {
      blade.first = blade.focus - kVisibleRows + 1;
    }
    blade.first = std::clamp(blade.first, 0, std::max(0, count - kVisibleRows));

    // The green bar glides to the focused row.
    const float target = a.y + (blade.focus - blade.first) * h;
    if (bar_y_ < 0 || std::fabs(bar_y_ - target) > h * 3) {
      bar_y_ = target;
    } else {
      bar_y_ += (target - bar_y_) * std::min(1.0f, ImGui::GetIO().DeltaTime * 22.0f);
    }
    if (count > 0 && !blade.rows[size_t(blade.focus)].header) {
      FocusBar(dl, {a.x - S(6), bar_y_ + S(3)}, {b.x + S(2), bar_y_ + h - S(3)});
    }

    for (int i = blade.first; i < std::min(count, blade.first + kVisibleRows); ++i) {
      const Row& row = blade.rows[size_t(i)];
      const float y = a.y + (i - blade.first) * h;
      row_rects_.push_back({i, ImVec4(a.x - S(5), y, b.x, y + h)});
      const bool focused = i == blade.focus && !row.header;
      float x = a.x + S(4);
      if (!row.icon.empty() || row.action == Do::kAchievement || row.action == Do::kAward) {
        const float isz = S(30);
        const ImVec2 i0 = {x, y + (h - isz) / 2};
        if (Texture* icon = Icon(row)) {
          dl->AddImage(icon->ref(), i0, {i0.x + isz, i0.y + isz}, {0, 0}, {1, 1},
                       row.dim ? C(120, 120, 120) : C(255, 255, 255));
          dl->AddRect({i0.x - S(1), i0.y - S(1)}, {i0.x + isz + S(1), i0.y + isz + S(1)},
                      C(20, 24, 30, 0.8f), 0, 0, std::max(1.0f, S(1)));
        } else {
          dl->AddRectFilled(i0, {i0.x + isz, i0.y + isz}, C(40, 48, 58, 0.8f));
          const ImVec2 q = fonts_.Measure(true, S(18), "?");
          dl->AddText(fonts_.Get(true), S(18), {i0.x + (isz - q.x) / 2, i0.y + (isz - q.y) / 2},
                      C(150, 160, 172), "?");
        }
        x += isz + S(10);
      }
      const float size = row.header ? S(18) : S(23);
      ImU32 colour = focused ? C(255, 255, 255) : C(232, 236, 240);
      if (row.header) {
        colour = C(170, 182, 196);
      } else if (row.dim && !focused) {
        colour = C(150, 160, 172);
      }
      const float value_room = row.value.empty()
                                   ? 0.0f
                                   : fonts_.Measure(false, S(20), row.value.c_str()).x + S(40);
      const std::string label = fonts_.Fit(true, size, row.label, b.x - x - value_room - S(8));
      const ImVec2 ts = fonts_.Measure(true, size, label.c_str());
      if (focused) {
        // Pressed into the glass.
        dl->AddText(fonts_.Get(true), size, {x, y + (h - ts.y) / 2 + S(1)}, C(40, 64, 10, 0.6f),
                    label.c_str());
      }
      dl->AddText(fonts_.Get(true), size, {x, y + (h - ts.y) / 2}, colour, label.c_str());
      float value_right = b.x - S(10);
      if (row.pictogram != Pictogram::kNone) {
        DrawPictogram(dl, row.pictogram, {b.x - S(20), y + h / 2}, S(24),
                      focused ? C(255, 255, 255) : C(222, 226, 232));
        value_right = b.x - S(42);
      }
      if (!row.value.empty()) {
        const ImVec2 vs = fonts_.Measure(false, S(20), row.value.c_str());
        ImU32 vc = focused ? C(240, 250, 230) : C(206, 214, 224);
        if (row.header) {
          vc = C(170, 182, 196);
        }
        if (IsOption(row.action)) {
          // Arrows around a value that left and right change.
          const float right = b.x - S(28);
          const float left = right - vs.x;
          const float cy = y + h / 2;
          dl->AddTriangleFilled({left - S(17), cy}, {left - S(8), cy - S(7)},
                                {left - S(8), cy + S(7)}, vc);
          dl->AddTriangleFilled({right + S(17), cy}, {right + S(8), cy - S(7)},
                                {right + S(8), cy + S(7)}, vc);
          dl->AddText(fonts_.Get(false), S(20), {left, y + (h - vs.y) / 2}, vc,
                      row.value.c_str());
        } else {
          dl->AddText(fonts_.Get(false), S(20), {value_right - vs.x, y + (h - vs.y) / 2}, vc,
                      row.value.c_str());
        }
      }
    }
    // A thin scroll bar when the rows don't fit.
    if (count > kVisibleRows) {
      const float track0 = a.y + S(4), track1 = a.y + h * kVisibleRows - S(4);
      const float x = b.x + S(6);
      dl->AddRectFilled({x - S(2), track0}, {x + S(2), track1}, C(30, 36, 44, 0.8f));
      const float span = track1 - track0;
      const float t0 = track0 + span * blade.first / count;
      const float t1 = track0 + span * std::min(count, blade.first + kVisibleRows) / count;
      dl->AddRectFilled({x - S(2), t0}, {x + S(2), t1}, C(196, 204, 214, 0.95f));
    }
  }

  // The focused row: a square bar of lime glass, lighter on its top half,
  // with a dark outline and a lit top edge.
  void FocusBar(ImDrawList* dl, ImVec2 a, ImVec2 b) { dcc::ui::FocusBar(dl, Pen(), a, b); }

  Texture* Icon(const Row& row) {
    if (row.icon.empty()) {
      return nullptr;
    }
    std::vector<uint8_t> png;
    auto it = pngs_.find(row.icon);
    if (it == pngs_.end()) {
      if (row.action == Do::kAchievement && G().title) {
        png = AchievementIconPng(*G().title, achievements_[size_t(row.index)].info.image_id);
      } else if (row.action == Do::kAward) {
        png = awards_[size_t(row.index)]->icon;
      }
      it = pngs_.emplace(row.icon, std::move(png)).first;
    }
    return icons_.Get(row.icon, it->second);
  }

  // One achievement or award, large.
  void DrawDetail(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const Blade& blade = blades_[blade_];
    const Row& row = blade.rows[size_t(detail_)];
    if (row.action == Do::kLeaderboardLevel) {
      DrawLevelTimes(dl, a, b, row.index);
      return;
    }
    const float isz = S(96);
    const ImVec2 i0 = {a.x + S(6), a.y + S(10)};
    if (Texture* icon = Icon(row)) {
      dl->AddImage(icon->ref(), i0, {i0.x + isz, i0.y + isz}, {0, 0}, {1, 1},
                   row.dim ? C(130, 130, 130) : C(255, 255, 255));
    } else {
      dl->AddRectFilled(i0, {i0.x + isz, i0.y + isz}, C(40, 48, 58, 0.8f));
    }
    dl->AddRect({i0.x - S(1), i0.y - S(1)}, {i0.x + isz + S(1), i0.y + isz + S(1)},
                C(170, 178, 190), 0, 0, std::max(1.0f, S(2)));
    const float x = i0.x + isz + S(18);
    const float room = b.x - x - S(8);
    std::string name = row.label;
    std::string value, description, when;
    if (row.action == Do::kAchievement) {
      const AchievementView& view = achievements_[size_t(row.index)];
      value = std::format("{}G", view.info.gamerscore);
      if (Secret(view)) {
        description = T("Keep playing to unlock this achievement.");
      } else {
        description = view.unlocked ? view.info.description : view.info.unachieved_description;
      }
      when = view.unlocked ? (view.unlock_time ? Tf("Unlocked on {}", FormatDate(view.unlock_time))
                                               : std::string(T("Unlocked")))
                           : std::string(T("Locked"));
    } else {
      const bool owned = dcc::avatar_awards::IsOwned(awards_[size_t(row.index)]->award);
      value = T("Avatar awards");
      description = T("Award an avatar item to the player.");
      when = owned ? T("Awarded") : T("Not awarded");
    }
    float y = i0.y;
    const std::string fitted = fonts_.Fit(true, S(24), name, room);
    dl->AddText(fonts_.Get(true), S(24), {x, y}, C(255, 255, 255), fitted.c_str());
    y += fonts_.Measure(true, S(24), fitted.c_str()).y + S(4);
    dl->AddText(fonts_.Get(true), S(20), {x, y}, C(214, 220, 228), value.c_str());
    y += fonts_.Measure(false, S(20), value.c_str()).y + S(6);
    dl->AddText(fonts_.Get(false), S(19), {x, y}, row.dim ? C(170, 182, 196) : C(220, 226, 232),
                when.c_str());
    // The description under the picture, wrapped.
    const float dy = i0.y + isz + S(18);
    dl->AddText(fonts_.Get(false), S(21), {a.x + S(6), dy}, C(232, 236, 240),
                description.c_str(), nullptr, b.x - a.x - S(16));
  }

  // A level's leaderboard: its region and number, then each profile's best time, the fastest
  // first, the profile playing now in lime.
  void DrawLevelTimes(ImDrawList* dl, ImVec2 a, ImVec2 b, int level) {
    static constexpr const char* kRegions[] = {"USA", "Europe", "Japan"};
    const auto& times = board_[size_t(level)];
    const dcc::Profile* me = dcc::ActiveProfile();
    float y = a.y + S(8);
    const std::string title =
        std::format("{} - {}", T(kRegions[level / dcc::leaderboards::kLevelsPerRegion]),
                    Tf("Level {}", level % dcc::leaderboards::kLevelsPerRegion + 1));
    dl->AddText(fonts_.Get(true), S(24), {a.x + S(6), y}, C(255, 255, 255), title.c_str());
    y += S(40);
    if (times.empty()) {
      dl->AddText(fonts_.Get(false), S(21), {a.x + S(6), y}, C(200, 208, 218),
                  T("Nobody has finished this level yet."));
      return;
    }
    const float rank_x = a.x + S(6), name_x = a.x + S(52);
    const float time_right = b.x - S(10);
    const float line = S(30);
    const int fit = std::max(1, int((b.y - y - S(6)) / line));
    for (size_t i = 0; i < times.size() && int(i) < fit; ++i) {
      const bool mine = me && times[i].xuid == me->xuid;
      const ImU32 ink = mine ? C(190, 240, 60) : C(232, 236, 240);
      if (i % 2 == 0) {
        dl->AddRectFilled({a.x, y - S(3)}, {b.x - S(4), y + line - S(5)}, C(255, 255, 255, 0.05f));
      }
      const std::string rank = std::format("{}", i + 1);
      dl->AddText(fonts_.Get(true), S(21), {rank_x, y}, ink, rank.c_str());
      const std::string time = dcc::leaderboards::FormatTime(times[i].time_ms);
      const float time_w = fonts_.Measure(true, S(21), time.c_str()).x;
      const std::string name =
          fonts_.Fit(false, S(21), times[i].gamertag, time_right - time_w - S(16) - name_x);
      dl->AddText(fonts_.Get(false), S(21), {name_x, y}, ink, name.c_str());
      dl->AddText(fonts_.Get(true), S(21), {time_right - time_w, y}, ink, time.c_str());
      y += line;
    }
  }

  // The gamer pictures in a grid under their sections' names, the picture in
  // use marked, the game's locked ones dark with a padlock.
  void DrawPicker(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    tile_rects_.clear();
    Picker& p = *picker_;
    // As many columns of about 54 as fit, then the pictures grown to fill the row.
    const float gap = S(9), head = S(24), caption = S(24);
    const float width = b.x - a.x - S(4);
    const int cols = std::max(1, int((width + gap) / (S(54) + gap)));
    const float tile = std::min(S(62), (width - float(cols - 1) * gap) / float(cols));
    picker_cols_ = cols;
    const ImVec2 v0 = {a.x - S(8), a.y - S(4)};
    const ImVec2 v1 = {b.x + S(4), b.y - caption};
    picker_view_ = ImVec4(v0.x, v0.y, v1.x, v1.y);

    // Where each section starts, and where the focused picture is.
    std::vector<float> starts;
    float y = 0.0f, focus_top = 0.0f;
    for (size_t sec = 0; sec < p.sections.size(); ++sec) {
      starts.push_back(y);
      const int count = int(p.sections[sec].items.size());
      if (int(sec) == p.section) {
        const int row = p.item / cols;
        focus_top = row == 0 ? y : y + head + float(row) * (tile + gap);
      }
      y += head + float((count + cols - 1) / cols) * (tile + gap) + S(4);
    }
    const float view = v1.y - a.y;
    const float most = std::max(0.0f, y - view);
    const float focus_bottom = starts[size_t(p.section)] + head +
                               float(p.item / cols + 1) * (tile + gap);
    float target = std::clamp(p.scroll, 0.0f, most);
    if (focus_top < target) {
      target = focus_top;
    } else if (focus_bottom > target + view) {
      target = focus_bottom - view;
    }
    target = std::clamp(target, 0.0f, most);
    p.scroll += (target - p.scroll) * std::min(1.0f, ImGui::GetIO().DeltaTime * 18.0f);
    if (std::fabs(target - p.scroll) < 0.5f) {
      p.scroll = target;
    }

    dl->PushClipRect(v0, v1, true);
    for (size_t sec = 0; sec < p.sections.size(); ++sec) {
      const PickerSection& section = p.sections[sec];
      const float sy = a.y + starts[sec] - p.scroll;
      const std::string title = fonts_.Fit(true, S(18), section.title, b.x - a.x);
      dl->AddText(fonts_.Get(true), S(18), {a.x + S(2), sy + S(2)}, C(170, 182, 196),
                  title.c_str());
      const float title_w = fonts_.Measure(true, S(18), title.c_str()).x;
      dl->AddLine({a.x + S(12) + title_w, sy + S(13)}, {b.x - S(2), sy + S(13)},
                  C(110, 120, 132, 0.6f), std::max(1.0f, S(1)));
      for (size_t i = 0; i < section.items.size(); ++i) {
        const PickerItem& item = section.items[i];
        const ImVec2 t0 = {a.x + S(2) + float(int(i) % cols) * (tile + gap),
                           sy + head + float(int(i) / cols) * (tile + gap)};
        const ImVec2 t1 = {t0.x + tile, t0.y + tile};
        tile_rects_.emplace_back(int(sec), int(i), ImVec4(t0.x, t0.y, t1.x, t1.y));
        const bool focused = int(sec) == p.section && int(i) == p.item;
        if (focused) {
          FocusBar(dl, {t0.x - S(5), t0.y - S(5)}, {t1.x + S(5), t1.y + S(5)});
        }
        dl->AddRectFilled({t0.x - S(1), t0.y - S(1)}, {t1.x + S(1), t1.y + S(1)},
                          C(16, 20, 26, 0.9f));
        DrawTilePicture(dl, item, t0, t1);
        if (item.locked) {
          dl->AddRectFilled(t0, t1, C(10, 12, 16, 0.55f));
          DrawPictogram(dl, Pictogram::kLock, {(t0.x + t1.x) / 2, (t0.y + t1.y) / 2}, S(30),
                        C(236, 238, 242));
        }
        dl->AddRect(t0, t1, focused ? C(255, 255, 255) : C(150, 160, 172), 0, 0,
                    std::max(1.0f, S(focused ? 2.0f : 1.0f)));
        if (item.key == chosen_key_) {
          // The picture in use: a lime tick in its corner.
          const ImVec2 c = {t1.x - S(8), t1.y - S(8)};
          dl->AddCircleFilled(c, S(9), C(20, 30, 8, 0.9f), 16);
          dl->AddCircleFilled(c, S(7.5f), C(144, 196, 52), 16);
          dl->PathLineTo({c.x - S(4), c.y});
          dl->PathLineTo({c.x - S(1), c.y + S(3)});
          dl->PathLineTo({c.x + S(4.5f), c.y - S(3.5f)});
          dl->PathStroke(C(255, 255, 255), 0, S(1.8f));
        }
      }
      if (sec == 0 && dcc::gamerpic::ConsolePictures().empty()) {
        // Only the avatar: how to get the console's pictures.
        const float x = a.x + S(2) + tile + gap * 2;
        dl->AddText(fonts_.Get(false), S(17), {x, sy + head + S(4)}, C(196, 204, 214),
                    T("Run tools/prepare_gamerpics.py for the console's pictures."), nullptr,
                    b.x - x - S(4));
      }
    }
    dl->PopClipRect();

    // Under the grid, what the focused picture is.
    const PickerItem& focused = p.sections[size_t(p.section)].items[size_t(p.item)];
    const char* what = nullptr;
    if (focused.locked) {
      what = T("Keep playing to unlock this picture.");
    } else if (focused.key == chosen_key_) {
      what = focused.key.empty() ? T("Your avatar") : T("In use");
    } else if (focused.key.empty()) {
      what = T("Your avatar");
    }
    if (what) {
      const std::string text = fonts_.Fit(false, S(19), what, b.x - a.x);
      const ImVec2 ts = fonts_.Measure(false, S(19), text.c_str());
      dl->AddText(fonts_.Get(false), S(19), {a.x + S(2), b.y - (caption + ts.y) / 2 + S(2)},
                  C(214, 220, 228), text.c_str());
    }
  }

  void DrawTilePicture(ImDrawList* dl, const PickerItem& item, ImVec2 t0, ImVec2 t1) {
    const ImU32 tint = item.locked ? C(150, 150, 150) : C(255, 255, 255);
    if (!item.key.empty()) {
      if (Texture* texture = icons_.Get("g:" + item.key, item.png); texture && texture->ready()) {
        dl->AddImage(texture->ref(), t0, t1, {0, 0}, {1, 1}, tint);
        return;
      }
      dl->AddRectFilled(t0, t1, C(40, 48, 58));
      return;
    }
    // The avatar's: its head and shoulders, as above the panel.
    GradientRect(dl, t0, t1, C(104, 112, 122), C(62, 68, 76), 0);
    if (picture_ && picture_->ready()) {
      const float w = float(picture_->width()), h = float(std::max(1, picture_->height()));
      const float u0 = 0.2f, u1 = 0.8f;
      const float v1 = std::min(1.0f, (u1 - u0) * w / h);
      dl->AddImage(picture_->ref(), t0, t1, {u0, 0.0f}, {u1, v1}, tint);
    } else {
      const float cx = (t0.x + t1.x) / 2, side = t1.x - t0.x;
      dl->PushClipRect(t0, t1, true);
      dl->AddCircleFilled({cx, t0.y + side * 0.38f}, side * 0.19f, C(200, 208, 218));
      dl->AddCircleFilled({cx, t1.y + side * 0.18f}, side * 0.36f, C(200, 208, 218));
      dl->PopClipRect();
    }
  }

  // Above the panel: the controller, the player's picture, the clock.
  void DrawTopBar(ImDrawList* dl) {
    const float y = p0_.y - S(21);
    // The battery of player 1's controller (not shown on a cable), then the
    // controller.
    {
      const float x = p0_.x + S(8);
      const dcc::pad::Battery battery = dcc::pad::ReadBattery();
      if (battery.shown) {
        const ImU32 ink = C(234, 236, 240);
        dl->AddRect({x, y - S(9)}, {x + S(31), y + S(9)}, ink, S(2), 0, S(2));
        dl->AddRectFilled({x + S(31), y - S(4)}, {x + S(35), y + S(4)}, ink, S(1));
        const int bars = std::max(0, battery.bars);
        for (int i = 0; i < bars; ++i) {
          dl->AddRectFilled({x + S(4) + float(i) * S(6.5f), y - S(5.5f)},
                            {x + S(8.5f) + float(i) * S(6.5f), y + S(5.5f)},
                            bars == 1 ? C(222, 64, 52) : ink);
        }
        if (battery.bars < 0) {
          const ImVec2 q = fonts_.Measure(true, S(15), "?");
          dl->AddText(fonts_.Get(true), S(15), {x + S(15.5f) - q.x / 2, y - q.y / 2}, ink, "?");
        }
      }
      // The controller, a grey silhouette with its Guide button.
      const float cx = x + S(62);
      const ImU32 grey = C(196, 198, 204);
      dl->AddRectFilled({cx - S(14), y - S(9)}, {cx + S(14), y + S(2)}, grey, S(6));
      dl->AddEllipseFilled({cx - S(9.5f), y + S(3)}, {S(6), S(8.5f)}, grey, 0.5f, 16);
      dl->AddEllipseFilled({cx + S(9.5f), y + S(3)}, {S(6), S(8.5f)}, grey, -0.5f, 16);
      dl->AddCircleFilled({cx - S(5), y - S(4)}, S(2.8f), C(70, 74, 82), 12);
    }
    // The picture of the player's avatar, or a silhouette.
    const ImVec2 pic0 = {(p0_.x + p1_.x) / 2 - S(23), p0_.y - S(57)};
    const ImVec2 pic1 = {pic0.x + S(46), pic0.y + S(48)};
    dl->AddRectFilled({pic0.x - S(2), pic0.y - S(2)}, {pic1.x + S(2), pic1.y + S(2)},
                      C(16, 18, 22, 0.8f));
    dl->AddRect({pic0.x - S(1), pic0.y - S(1)}, {pic1.x + S(1), pic1.y + S(1)}, C(190, 196, 204),
                0, 0, std::max(1.0f, S(1)));
    if (chosen_ && chosen_->ready()) {
      // The gamer picture, square in the middle of the frame.
      const float side = std::min(pic1.x - pic0.x, pic1.y - pic0.y);
      const ImVec2 q0 = {(pic0.x + pic1.x - side) / 2, (pic0.y + pic1.y - side) / 2};
      GradientRect(dl, pic0, pic1, C(104, 112, 122), C(62, 68, 76), 0);
      dl->AddImage(chosen_->ref(), q0, {q0.x + side, q0.y + side}, {0, 0}, {1, 1},
                   C(255, 255, 255));
    } else if (picture_ && picture_->ready()) {
      // The picture shows the whole avatar: keep its head and shoulders, as a
      // gamer picture does.
      GradientRect(dl, pic0, pic1, C(104, 112, 122), C(62, 68, 76), 0);
      const float w = float(picture_->width()), h = float(std::max(1, picture_->height()));
      const float u0 = 0.2f, u1 = 0.8f;
      const float v1 = std::min(1.0f, (u1 - u0) * w * (48.0f / 46.0f) / h);
      dl->AddImage(picture_->ref(), pic0, pic1, {u0, 0.0f}, {u1, v1}, C(255, 255, 255));
    } else {
      GradientRect(dl, pic0, pic1, C(104, 112, 122), C(62, 68, 76), 0);
      dl->AddCircleFilled({(pic0.x + pic1.x) / 2, pic0.y + S(18)}, S(9), C(200, 208, 218));
      dl->AddCircleFilled({(pic0.x + pic1.x) / 2, pic1.y + S(8)}, S(17), C(200, 208, 218));
    }
    const std::string clock = Clock();
    const ImVec2 ts = fonts_.Measure(true, S(20), clock.c_str());
    dl->AddText(fonts_.Get(true), S(20), {p1_.x - ts.x - S(2), y - ts.y / 2}, C(236, 240, 246),
                clock.c_str());
  }

  // Below the panel: what the buttons do.
  void DrawLegend(ImDrawList* dl) {
    const float y = p1_.y + S(21);
    float x = p0_.x + S(14);
    auto hint = [&](char letter, const char* text) {
      const float r = S(11.5f);
      ButtonGlyph(dl, fonts_, {x + r, y}, r, letter, alpha_);
      x += r * 2 + S(5);
      const ImVec2 ts = fonts_.Measure(true, S(20), text);
      const ImVec2 at = {x, std::floor(y - ts.y / 2)};
      dl->AddText(fonts_.Get(true), S(20), {at.x + S(1), at.y + S(1)}, C(0, 0, 0, 0.7f), text);
      dl->AddText(fonts_.Get(true), S(20), at, C(236, 238, 242), text);
      x += ts.x + S(22);
    };
    if (confirm_) {
      hint('A', T("Select"));
      hint('B', T("Back"));
      return;
    }
    if (detail_ < 0) {
      hint('A', FocusedOption() ? T("Change") : T("Select"));
    }
    hint('B', T("Back"));
    if (detail_ < 0 && !picker_) {
      // As the console's guide had Y for its dashboard, Y leaves the game.
      hint('Y', T("Quit game"));
    }
    // What the focused option does, under the buttons.
    if (const char* help = FocusedHelp()) {
      const float size = S(18);
      const float wrap = p1_.x - p0_.x - S(28);
      const ImVec2 at = {p0_.x + S(14), y + S(22)};
      ImFont* font = fonts_.Get(false);
      dl->AddText(font, size, {at.x + S(1), at.y + S(1)}, C(0, 0, 0, 0.7f), T(help), nullptr,
                  wrap);
      dl->AddText(font, size, at, capture_ >= 0 ? C(240, 250, 230) : C(206, 212, 220), T(help),
                  nullptr, wrap);
    }
  }

  // "Quit the game?", over the panel.
  void DrawConfirm(ImDrawList* dl, ImVec2 c) {
    dl->AddRectFilled(p0_, p1_, C(0, 0, 0, 0.5f), S(2));
    const ImVec2 a = {c.x - S(220), c.y - S(92)};
    const ImVec2 b = {c.x + S(220), c.y + S(96)};
    dl->AddRectFilled({a.x - S(2), a.y}, {b.x + S(4), b.y + S(6)}, C(0, 0, 0, 0.5f), S(2));
    GradientRect(dl, a, b, C(84, 94, 106), C(60, 68, 79), S(2));
    dl->AddRect({a.x - S(1), a.y - S(1)}, {b.x + S(1), b.y + S(1)}, C(16, 20, 26, 0.9f), S(2), 0,
                std::max(1.0f, S(1)));
    dl->AddRect(a, b, C(158, 166, 178), S(2), 0, std::max(1.0f, S(2)));
    float y = a.y + S(14);
    const char* title = T("Quit Doritos Crash Course?");
    dl->AddText(fonts_.Get(true), S(23), {a.x + S(18), y}, C(255, 255, 255), title);
    y += S(32);
    dl->AddText(fonts_.Get(false), S(19), {a.x + S(18), y}, C(206, 214, 224),
                T("The progress is saved after every race."), nullptr, b.x - a.x - S(36));
    y += S(38);
    const char* options[2] = {T("Quit"), T("Cancel")};
    for (int i = 0; i < 2; ++i) {
      const ImVec2 r0 = {a.x + S(12), y + i * S(38)};
      const ImVec2 r1 = {b.x - S(12), r0.y + S(34)};
      confirm_rects_[size_t(i)] = ImVec4(r0.x, r0.y, r1.x, r1.y);
      if (confirm_->focus == i) {
        FocusBar(dl, r0, r1);
      }
      const ImVec2 ts = fonts_.Measure(true, S(22), options[i]);
      dl->AddText(fonts_.Get(true), S(22), {r0.x + S(10), r0.y + (S(34) - ts.y) / 2},
                  C(255, 255, 255), options[i]);
    }
  }

  struct Confirm {
    int focus = 1;  // "Cancel" first, a stray A press doesn't quit
  };

  Fonts fonts_;
  std::array<Blade, kBladeCount> blades_;
  dcc::leaderboards::Board board_;  // read when the guide opens
  std::vector<AchievementView> achievements_;
  std::vector<const dcc::avatar_awards::Award*> awards_;
  std::map<std::string, std::vector<uint8_t>> pngs_;
  IconCache icons_;
  std::unique_ptr<Texture> picture_;
  std::unique_ptr<Texture> chosen_;  // the profile's gamer picture, if not its avatar's
  std::string chosen_key_;
  std::optional<Picker> picker_;
  std::vector<std::tuple<int, int, ImVec4>> tile_rects_;  // section, picture, corners
  ImVec4 picker_view_{};
  int picker_cols_ = 7;
  std::string gamertag_;
  std::optional<Confirm> confirm_;
  std::array<ImVec4, 2> confirm_rects_{};
  std::vector<std::pair<int, ImVec4>> card_rects_;
  std::vector<std::pair<int, ImVec4>> row_rects_;
  int capture_ = -1;  // the key row (KeyRows) waiting for a key, -1 for none
  int signin_user_ = -1;           // the player the Players blade signs in, -1 for the list
  bool signin_from_game_ = false;  // the game asked for the sign-in: done, the guide closes
  std::vector<dcc::Profile> signin_choices_;
  double capture_at_ = 0.0;
  std::function<void()> after_close_;

  int blade_ = kHome;
  int detail_ = -1;
  bool start_ = false;
  bool closing_ = false;
  double opened_at_ = 0, closed_at_ = 0;
  float slide_ = 0.0f;
  float bar_y_ = -1.0f;
  float alpha_ = 1.0f, scale_ = 1.0f, fan_ = 1.0f;
  ImVec2 p0_{}, p1_{};
  uint16_t pad_buttons_ = 0xFFFF, nav_held_ = 0;
  double nav_repeat_at_ = 0;
  double key_pressed_at_ = -1.0;
};

// --- The achievement pop-up ----------------------------------------------------------

class Toast final : public rex::ui::DialogBase {
 public:
  explicit Toast(const Fonts& fonts) : fonts_(fonts) {}

  void Push(Notice notice) {
    std::lock_guard lock(mutex_);
    queue_.push_back(std::move(notice));
  }

  bool NeedsContinuousPaint() const override {
    std::lock_guard lock(mutex_);
    return !queue_.empty() || showing_;
  }

  bool Draw(ImGuiIO& io) override {
    WatchGuide();
    const double now = Now();
    if (!showing_) {
      std::lock_guard lock(mutex_);
      if (queue_.empty()) {
        return true;
      }
      current_ = queue_.front();
      queue_.pop_front();
      showing_ = true;
      started_ = now;
      icon_.reset();
      std::vector<uint8_t> png = current_.png;
      if (current_.kind == Notice::Kind::kAchievement && G().title) {
        png = AchievementIconPng(*G().title, current_.achievement.image_id);
      } else if (current_.kind == Notice::Kind::kGamerPicture && G().title) {
        png = AchievementIconPng(*G().title, current_.image_id);
      }
      {
        int w = 0, h = 0;
        std::vector<uint8_t> rgba;
        if (!png.empty() && dcc::ui::DecodePng(png.data(), png.size(), &w, &h, &rgba)) {
          icon_ = std::make_unique<Texture>();
          icon_->Set(w, h, rgba.data());
        }
      }
      portuguese = G().title && dcc::ui::UsePortuguese(uint32_t(G().title->GetUserLanguage()));
      Play(Sound::kNotify);
    }
    const float t = float(now - started_);
    if (t >= kTotal) {
      showing_ = false;
      icon_.reset();
      return true;
    }
    Paint(ImGui::GetForegroundDrawList(), io.DisplaySize, t);
    return true;
  }

 private:
  // The guide was hidden from outside when a frame went by without it: tell
  // the game the system UI is down.
  void WatchGuide() {
    if (G().told_game.load() && ImGui::GetFrameCount() - G().guide_frame > 2) {
      TellGame(false);
    }
  }

  // The console's pop-up: the player's ring with a picture in it, and a
  // grey pill unrolling from it with two lines of light text. The picture
  // turns between the achievement's own and a trophy, as the console's turned
  // between its logo and a trophy.
  static constexpr float kAppear = 0.55f, kHold = 6.0f, kLeave = 0.45f;
  static constexpr float kTotal = kAppear + kHold + kLeave;

  void Paint(ImDrawList* dl, ImVec2 size, float t) {
    const float s = std::min(size.x / 1280.0f, size.y / 720.0f);
    const float h = 66 * s;           // the pill's height
    const float ring = h / 2 - 2 * s; // the ring's radius
    const float fs = 22.5f * s;
    const char* title = T("Achievement unlocked");
    std::string text_line = std::format("{}G - {}", current_.achievement.gamerscore,
                                        current_.achievement.label);
    if (current_.kind == Notice::Kind::kAvatarAward) {
      title = T("Avatar award unlocked");
      text_line = current_.name;
    } else if (current_.kind == Notice::Kind::kGamerPicture) {
      title = T("Gamer picture unlocked");
      text_line = current_.name;
    }
    const std::string line = fonts_.Fit(false, fs, text_line, 560 * s);
    const ImVec2 t1 = fonts_.Measure(false, fs, title);
    const ImVec2 t2 = fonts_.Measure(false, fs, line.c_str());
    const float start = 2 * ring + 4 * s;  // the pill hidden behind the ring
    const float full = start + 12 * s + std::max(t1.x, t2.x) + h * 0.45f;

    // The ring comes in large, the pill unrolls from it as the ring settles
    // and the text fades in; then the other way round.
    float ring_scale = 1.0f, ring_alpha = 1.0f, unroll = 1.0f, text = 1.0f;
    if (t < kAppear) {
      const float k = t / kAppear;
      if (k < 0.35f) {
        const float q = k / 0.35f;
        ring_alpha = q;
        ring_scale = 0.7f + 0.55f * Ease(q);
        unroll = 0.0f;
        text = 0.0f;
      } else {
        const float q = (k - 0.35f) / 0.65f;
        ring_scale = 1.25f - 0.25f * Ease(q);
        unroll = Ease(q);
        text = std::clamp((q - 0.4f) / 0.6f, 0.0f, 1.0f);
      }
    } else if (t > kAppear + kHold) {
      const float q = std::clamp((t - kAppear - kHold) / kLeave, 0.0f, 1.0f);
      text = std::clamp(1.0f - q * 2.5f, 0.0f, 1.0f);
      unroll = 1.0f - Ease(std::clamp((q - 0.1f) / 0.6f, 0.0f, 1.0f));
      ring_scale = 1.0f - 0.3f * Ease(std::clamp((q - 0.5f) / 0.5f, 0.0f, 1.0f));
      ring_alpha = 1.0f - std::clamp((q - 0.55f) / 0.45f, 0.0f, 1.0f);
    }
    const ImVec2 c = {size.x / 2, size.y - 82 * s};
    const ImVec2 a = {std::floor(c.x - full / 2), c.y - h / 2};
    const ImVec2 b = {a.x + start + (full - start) * unroll, c.y + h / 2};
    const ImVec2 dc = {a.x + h / 2, c.y};

    if (unroll > 0.0f) {
      // A grey pill, a little lighter at the top, with a light grey rim.
      dl->AddRectFilled({a.x + s, a.y + 3 * s}, {b.x + 2 * s, b.y + 5 * s}, Rgba(0, 0, 0, 0.35f),
                        h / 2);
      GradientRect(dl, a, b, Rgba(78, 78, 82, 0.93f), Rgba(42, 42, 45, 0.93f), h / 2);
      const float gloss_end = b.x - h * 0.45f, gloss_fade = b.x - h * 1.1f;
      if (gloss_fade > a.x + h * 0.6f) {
        dl->AddRectFilledMultiColor({a.x + h * 0.6f, a.y + 3 * s}, {gloss_fade, c.y - s},
                                    Rgba(255, 255, 255, 0.08f), Rgba(255, 255, 255, 0.08f),
                                    Rgba(255, 255, 255, 0.0f), Rgba(255, 255, 255, 0.0f));
        dl->AddRectFilledMultiColor({gloss_fade, a.y + 3 * s}, {gloss_end, c.y - s},
                                    Rgba(255, 255, 255, 0.08f), Rgba(255, 255, 255, 0.0f),
                                    Rgba(255, 255, 255, 0.0f), Rgba(255, 255, 255, 0.0f));
      }
      dl->AddRect(a, b, Rgba(160, 160, 164, 0.95f), h / 2, 0, std::max(1.0f, 1.8f * s));
    }

    if (ring_alpha > 0.0f) {
      const float r = ring * ring_scale;
      const float band = 6.5f * s * ring_scale;
      const float mid = r - band / 2 - s;
      dl->AddCircleFilled(dc, r, Rgba(18, 18, 20, ring_alpha), 48);
      // The four quarters, player 1's (top left) lit green with a glow.
      constexpr float kQuarter = 1.5708f, kGap = 0.16f;
      constexpr float kStarts[4] = {3.14159f, 4.71239f, 1.5708f, 0.0f};
      for (int q = 0; q < 4; ++q) {
        const float a0 = kStarts[q] + kGap / 2, a1 = kStarts[q] + kQuarter - kGap / 2;
        if (q == 0) {
          dl->PathArcTo(dc, mid, a0, a1, 14);
          dl->PathStroke(Rgba(120, 210, 40, 0.25f * ring_alpha), 0, band * 1.9f);
        }
        dl->PathArcTo(dc, mid, a0, a1, 14);
        dl->PathStroke(q == 0 ? Rgba(124, 204, 38, ring_alpha) : Rgba(96, 96, 100, ring_alpha), 0,
                       band);
        dl->PathArcTo(dc, mid + band * 0.22f, a0 + 0.05f, a1 - 0.05f, 14);
        dl->PathStroke(q == 0 ? Rgba(196, 244, 120, 0.7f * ring_alpha)
                              : Rgba(150, 150, 156, 0.55f * ring_alpha),
                       0, band * 0.28f);
      }
      // The middle: the picture, then a trophy, turning.
      const float inner = r - band - 2.5f * s;
      if (inner > 2.0f) {
        dl->AddCircleFilled(dc, inner, Rgba(12, 12, 14, ring_alpha), 40);
        float picture = 1.0f;  // how much of the picture shows, against the trophy
        if (icon_ && icon_->ready()) {
          const float since = t - kAppear - 0.6f;
          if (since > 0.0f) {
            const float phase = std::fmod(since, 2.2f);
            // The trophy from 0 to 1.1 s, the picture from 1.1 to 2.2, crossfading.
            picture = phase < 1.1f ? 1.0f - std::clamp(phase / 0.2f, 0.0f, 1.0f) +
                                         std::clamp((phase - 0.9f) / 0.2f, 0.0f, 1.0f)
                                   : 1.0f - std::clamp((phase - 2.0f) / 0.2f, 0.0f, 1.0f);
            picture = std::clamp(picture, 0.0f, 1.0f);
          }
          const float half = inner * 0.94f;
          dl->AddImageRounded(icon_->ref(), {dc.x - half, dc.y - half}, {dc.x + half, dc.y + half},
                              {0, 0}, {1, 1}, Rgba(255, 255, 255, picture * ring_alpha), half);
        } else {
          picture = 0.0f;
        }
        if (picture < 1.0f) {
          const Pictogram kind = current_.kind == Notice::Kind::kAvatarAward    ? Pictogram::kShirt
                                 : current_.kind == Notice::Kind::kGamerPicture ? Pictogram::kPicture
                                                                                : Pictogram::kTrophy;
          DrawPictogram(dl, kind, dc, inner * 1.25f,
                        Rgba(240, 240, 242, (1.0f - picture) * ring_alpha));
        }
        // Glass over the middle.
        dcc::ui::RadialGradient(dl, {dc.x, dc.y - inner * 0.45f}, {inner * 0.75f, inner * 0.4f},
                                Rgba(255, 255, 255, 0.22f * ring_alpha),
                                Rgba(255, 255, 255, 0.0f));
      }
    }

    if (text > 0.0f) {
      const float x = dc.x + ring + 10 * s;
      dl->PushClipRect({x, a.y}, {b.x - h * 0.3f, b.y}, true);
      const float y1 = std::floor(c.y - t1.y + 1 * s), y2 = std::floor(c.y - 1 * s);
      const ImU32 shadow = Rgba(0, 0, 0, 0.6f * text);
      const ImU32 ink = Rgba(228, 228, 232, text);
      dl->AddText(fonts_.Get(false), fs, {x + s, y1 + s}, shadow, title);
      dl->AddText(fonts_.Get(false), fs, {x, y1}, ink, title);
      dl->AddText(fonts_.Get(false), fs, {x + s, y2 + s}, shadow, line.c_str());
      dl->AddText(fonts_.Get(false), fs, {x, y2}, ink, line.c_str());
      dl->PopClipRect();
    }
  }

  Fonts fonts_;
  mutable std::mutex mutex_;
  std::deque<Notice> queue_;
  Notice current_;
  bool showing_ = false;
  double started_ = 0;
  std::unique_ptr<Texture> icon_;
};

// A pop-up, from any thread.
void Notify(Notice notice) {
  Shared& g = G();
  std::lock_guard lock(g.pending_mutex);
  if (g.toast) {
    g.toast->Push(std::move(notice));
  } else {
    g.pending.push_back(std::move(notice));
  }
}

// --- Registration ------------------------------------------------------------------

// The F1 key (ui.bind.guide): the overlay never shows, it opens or closes the
// guide with its animation.
class GuideKey final : public rex::ui::DialogBase {
 public:
  bool Draw(ImGuiIO&) override { return false; }
  bool OnToggle() override {
    if (dcc::pad::OnScreen(dcc::pad::Screen::kGuide)) {
      G().close_requested = true;
    } else {
      Open(false);
    }
    return true;
  }
};

std::unique_ptr<rex::ui::IDialog> MakeKey(rex::ui::IUISystem&) {
  return std::make_unique<GuideKey>();
}

std::unique_ptr<rex::ui::IDialog> MakeGuide(rex::ui::IUISystem& ui) {
  return std::make_unique<Guide>(dcc::ui::LoadFonts(ui.GetFonts()));
}

constexpr rex::ui::OverlayConfig kOverlays[] = {
    {"guide", {rex::VirtualKey::kF1}, MakeKey},
    {"guide_menu", {rex::VirtualKey::kNone}, MakeGuide},
};

}  // namespace

void Register(rex::ui::IUISystem& ui, std::function<void()> quit) {
  Shared& g = G();
  g.ui = &ui;
  g.quit = std::move(quit);
  g.settings = std::make_unique<GuideSettings>();
  if (auto registered = REX_SETTINGS().Register(*g.settings); !registered) {
    REXLOG_WARN("Guide: settings not registered, {}", registered.error().message);
  }
  dcc::sounds::SetEnabled(g.settings->sounds.Get());
  if (auto added = ui.AddOverlays(kOverlays); !added) {
    REXLOG_WARN("Guide: overlay not added ({})", added.error().message);
  }
  // The Guide button opens it; once open, the guide reads the button itself.
  dcc::pad::OnPress(rex::hid::kPadGuide, [] {
    if (!dcc::pad::OnScreen(dcc::pad::Screen::kGuide)) {
      Open(false);
    }
  });
}

void Attach(rex::kernel::TitleRuntime& title, rex::apu::IAudioSystem& audio) {
  Shared& g = G();
  g.title = &title;
  dcc::sounds::Init(audio);
  if (!g.ui) {
    return;
  }
  // The pop-ups replace ReXGlue's achievement toast, which is moved out of
  // sight (its gap from the screen's edge is only used by the toast). Once:
  // the pop-ups stay when the game is started again.
  g.ui->PostTask([] {
    Shared& g = G();
    if (g.toast) {
      return;
    }
    g.ui->GetStyle().metrics.toast_padding = -100000.0f;
    auto toast = std::make_unique<Toast>(dcc::ui::LoadFonts(g.ui->GetFonts()));
    {
      std::lock_guard lock(g.pending_mutex);
      for (Notice& notice : g.pending) {
        toast->Push(std::move(notice));
      }
      g.pending.clear();
      g.toast = toast.get();
    }
    g.ui->AddDialog(std::move(toast));
  });
  g.unlock_listener = title.GetAchievementManager().RegisterNotificationCallback(
      [](const rex::xam::AchievementEvent& event) {
        Notice notice;
        notice.achievement = event.achievement;
        Notify(std::move(notice));
      });
  // The avatar items the game gives pop up the same way, as on a console.
  dcc::avatar_awards::OnGranted([](const dcc::avatar_awards::Award& award) {
    Notice notice;
    notice.kind = Notice::Kind::kAvatarAward;
    notice.name = award.name;
    notice.png = award.icon;
    Notify(std::move(notice));
  });
  // And the gamer pictures, with their picture from the game's title data.
  dcc::gamerpic::OnAwarded([](uint32_t /*title_id*/, uint32_t picture_id) {
    Notice notice;
    notice.kind = Notice::Kind::kGamerPicture;
    notice.name = "Doritos Crash Course";
    notice.image_id = 0x20000u | picture_id;
    Notify(std::move(notice));
  });
}

void Release() {
  Shared& g = G();
  // The achievement manager goes with the game: the listener has to go first.
  g.unlock_listener.Reset();
  g.title = nullptr;
}

void Detach() {
  Release();
  dcc::avatar_awards::OnGranted(nullptr);
  dcc::gamerpic::OnAwarded(nullptr);
  {
    std::lock_guard lock(G().pending_mutex);
    G().toast = nullptr;
  }
  dcc::sounds::Shutdown();
}

bool Open(bool achievements) {
  Shared& g = G();
  if (!g.ui || !g.title || dcc::pad::OnScreen(dcc::pad::Screen::kAvatarEditor)) {
    return false;
  }
  g.want_achievements = achievements;
  g.ui->PostTask([] { G().ui->ShowOverlay("guide_menu", true); });
  return true;
}

bool OpenSignIn(uint32_t user, bool from_game) {
  Shared& g = G();
  if (!g.ui || !g.title || user == 0 || user >= dcc::players::kPlayers ||
      dcc::pad::OnScreen(dcc::pad::Screen::kAvatarEditor)) {
    return false;
  }
  if (dcc::pad::OnScreen(dcc::pad::Screen::kGuide)) {
    return false;  // already up: the player signs in from its Players blade
  }
  g.want_signin = int(user);
  g.signin_from_game = from_game;
  g.ui->PostTask([] { G().ui->ShowOverlay("guide_menu", true); });
  return true;
}

}  // namespace dcc::guide

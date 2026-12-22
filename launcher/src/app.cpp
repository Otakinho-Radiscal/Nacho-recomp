// nacho-recomp launcher: the screens (see app.h).

#include "app.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <string_view>

#include <SDL3/SDL.h>

namespace nacho {

namespace {

using dcc::ui::Pictogram;

constexpr double kOpenTime = 0.45;
constexpr float kTileW = 372.0f, kTileH = 228.0f, kTileGap = 16.0f;
constexpr float kShrink = 0.8f;  // each tile further back, to this size
constexpr float kRowX = 92.0f, kRowY = 196.0f;

double Now() { return double(SDL_GetTicksNS()) / 1e9; }

// 4:05, or 1:02:30.
std::string Clock(double seconds) {
  const int s = std::max(0, int(seconds));
  char text[32];
  if (s >= 3600) {
    std::snprintf(text, sizeof(text), "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
  } else {
    std::snprintf(text, sizeof(text), "%d:%02d", s / 60, s % 60);
  }
  return text;
}

float Ease(float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
}

// Moves |value| towards |target|, quicker the further it is.
void Glide(float* value, float target, float speed) {
  *value += (target - *value) * std::min(1.0f, ImGui::GetIO().DeltaTime * speed);
  if (std::fabs(target - *value) < 0.001f) {
    *value = target;
  }
}

std::string Clock() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char text[16];
  std::strftime(text, sizeof(text), "%H:%M", &local);
  return text;
}

std::vector<uint8_t> ReadFile(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), {});
}

// A picture from a PNG file, or none.
std::unique_ptr<dcc::ui::Texture> PngTexture(const std::filesystem::path& path) {
  const std::vector<uint8_t> png = ReadFile(path);
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;
  if (png.empty() || !dcc::ui::DecodePng(png.data(), png.size(), &w, &h, &rgba)) {
    return nullptr;
  }
  auto texture = std::make_unique<dcc::ui::Texture>();
  texture->Set(w, h, rgba.data());
  return texture;
}

// The picture of a profile's avatar that the game saves (avatar.thumb: "DCCP",
// width, height, 0, then RGBA): whole, or cut to its head and shoulders.
std::unique_ptr<dcc::ui::Texture> AvatarTexture(const std::filesystem::path& path, bool face) {
  const std::vector<uint8_t> data = ReadFile(path);
  if (data.size() < 16) {
    return nullptr;
  }
  uint32_t w = 0, h = 0;
  std::memcpy(&w, data.data() + 4, 4);
  std::memcpy(&h, data.data() + 8, 4);
  if (w == 0 || h == 0 || w > 4096 || h > 4096 || data.size() < 16 + size_t(w) * h * 4) {
    return nullptr;
  }
  auto texture = std::make_unique<dcc::ui::Texture>();
  if (!face) {
    texture->Set(int(w), int(h), &data[16]);
    return texture;
  }
  // The middle 60% across, as tall as wide, from the top.
  const uint32_t x0 = w / 5, side = std::min(w - 2 * x0, h);
  std::vector<uint8_t> square(size_t(side) * side * 4);
  for (uint32_t y = 0; y < side; ++y) {
    std::memcpy(&square[size_t(y) * side * 4], &data[16 + (size_t(y) * w + x0) * 4], size_t(side) * 4);
  }
  texture->Set(int(side), int(side), square.data());
  return texture;
}

}  // namespace

const char* App::T(const char* en) const {
  static const std::map<std::string_view, const char*> kPortuguese = {
      {"Play", "Jogar"},
      {"Game files", "Arquivos do jogo"},
      {"Build", "Compilar"},
      {"System", "Sistema"},
      {"Build it first", "Compile antes"},
      {"Starts the game.", "Abre o jogo."},
      {"The game isn't built yet: build it in the Build channel.",
       "O jogo ainda não foi compilado: compile no canal Compilar."},
      {"Game folder", "Pasta do jogo"},
      {"Opens the port's folder: the game's files, saves and logs.",
       "Abre a pasta do port: os arquivos do jogo, os saves e os registros."},
      {"Profiles", "Perfis"},
      {"Who plays: pick one when the game starts.",
       "Quem joga: escolha um quando o jogo abrir."},
      {"Look in a folder", "Procurar numa pasta"},
      {"Pick your console's drive, a USB stick or a folder: the launcher finds the packages in it. Only the game "
       "is needed; the others add to it.",
       "Escolha o HD do console, um pendrive ou uma pasta: o launcher acha os pacotes nela. Só o jogo é "
       "necessário; os outros acrescentam."},
      {"Ready", "Pronto"},
      {"Missing", "Falta"},
      {"Not there", "Não tem"},
      {"Extracted", "Extraído"},
      {"Applied", "Aplicado"},
      {"Installed", "Instalada"},
      {"Title update", "Title update"},
      {"City Lights DLC", "DLC City Lights"},
      {"Avatars", "Avatares"},
      {"Guide sounds", "Sons do guia"},
      {"Gamer pictures", "Imagens do jogador"},
      {"The game's Xbox Live Arcade package, from Content\\0000000000000000\\58410A71\\000D0000 on your "
       "console. Needed.",
       "O pacote Xbox Live Arcade do jogo, de Content\\0000000000000000\\58410A71\\000D0000 no seu console. "
       "Necessário."},
      {"There are two: the second (0.0.2.2) adds the City Lights achievements, both the avatar awards. "
       "The launcher takes the most recent. They are in Content\\0000000000000000\\58410A71\\000B0000.",
       "São dois: o segundo (0.0.2.2) traz as conquistas da City Lights, os dois os prêmios de avatar. "
       "O launcher usa o mais recente. Eles ficam em Content\\0000000000000000\\58410A71\\000B0000."},
      {"Applied: %s", "Aplicado: %s"},
      {"London and Vegas, from Content\\0000000000000000\\58410A71\\00000002. Needs the title update.",
       "Londres e Vegas, de Content\\0000000000000000\\58410A71\\00000002. Precisa do title update."},
      {"The avatar parts come from the system update 17559 (the USB one, $SystemUpdate), and your avatar "
       "from your profile (Content\\E000...\\FFFE07D1\\00010000).",
       "As peças de avatar vêm da atualização do sistema 17559 (a de USB, $SystemUpdate), e o seu avatar, "
       "do seu perfil (Content\\E000...\\FFFE07D1\\00010000)."},
      {"The console's guide sounds, from the system update 17559 ($SystemUpdate).",
       "Os sons do guia do console, da atualização do sistema 17559 ($SystemUpdate)."},
      {"The pictures every Xbox 360 came with, from the system update 17559 ($SystemUpdate).",
       "As imagens que vinham em todo Xbox 360, da atualização do sistema 17559 ($SystemUpdate)."},
      {"Build now", "Compilar agora"},
      {"Turns the game into a PC program. The first time takes a few minutes.",
       "Transforma o jogo num programa de PC. Da primeira vez leva alguns minutos."},
      {"Needs the game's files and the compiler first.",
       "Precisa dos arquivos do jogo e do compilador antes."},
      {"Compiler", "Compilador"},
      {"Visual Studio with C++ and Clang 20 or newer.",
       "O Visual Studio com C++ e o Clang 20 ou mais novo."},
      {"CMake and Ninja, which come with Visual Studio.",
       "O CMake e o Ninja, que vêm com o Visual Studio."},
      {"The library the port is built on, with the port's patches.",
       "A biblioteca em cima da qual o port é feito, com os patches do port."},
      {"Found", "Achado"},
      {"About", "Sobre"},
      {"Log", "Registro"},
      {"Everything the commands said", "Tudo o que os comandos disseram"},
      {"What the launcher's commands said, to see what went wrong.",
       "O que os comandos do launcher disseram, para ver o que deu errado."},
      {"Quit", "Sair"},
      {"Closes the launcher.", "Fecha o launcher."},
      {"Select", "Selecionar"},
      {"Back", "Voltar"},
      {"Cancel", "Cancelar"},
      {"Close", "Fechar"},
      {"Working...", "Trabalhando..."},
      {"Done.", "Pronto."},
      {"It didn't work.", "Não deu certo."},
      {"Took %s", "Levou %s"},
      {"Report a problem", "Avisar de um problema"},
      {"Missing: A opens Microsoft's installer with C++ and Clang already selected.",
       "Falta: o A abre o instalador da Microsoft com o C++ e o Clang já marcados."},
      {"Getting the compiler", "Buscando o compilador"},
      {"Build from scratch", "Compilar do zero"},
      {"Update", "Atualizar"},
      {"Looking...", "Procurando..."},
      {"Looking on GitHub for a new version.", "Procurando uma versão nova no GitHub."},
      {"Couldn't look", "Não deu para procurar"},
      {"GitHub didn't answer: A looks again.", "O GitHub não respondeu: o A procura de novo."},
      {"There is a new version. This folder is a copy of the repository: update it with git pull.",
       "Tem uma versão nova. Esta pasta é uma cópia do repositório: atualize com git pull."},
      {"A new version is out: A downloads its installer, and the launcher closes for it to install. The game's "
       "files, the profiles and the saves stay.",
       "Saiu uma versão nova: o A baixa o instalador dela, e o launcher fecha para ele instalar. Os arquivos do "
       "jogo, os perfis e os saves ficam."},
      {"A new version is out: A opens its page.", "Saiu uma versão nova: o A abre a página dela."},
      {"Up to date", "Atualizado"},
      {"New: %s", "Nova: %s"},
      {"This is the newest version. A opens the releases' page.",
       "Esta é a versão mais nova. O A abre a página dos releases."},
      {"Downloading the new version", "Baixando a versão nova"},
      {"Install", "Instalar"},
      {"The installer didn't start: ", "O instalador não abriu: "},
      {"Updated", "Atualizado"},
      {"nacho-recomp was updated: build it again in the Build channel.",
       "O nacho-recomp foi atualizado: compile de novo no canal Compilar."},
      {"nacho-recomp was updated: this builds the game again from scratch, which takes as long as the first "
       "build. The saves stay.",
       "O nacho-recomp foi atualizado: isto compila o jogo de novo do zero, o que demora como a primeira "
       "compilação. Os saves ficam."},
      {"Reset game settings", "Restaurar ajustes"},
      {"Resetting the game's settings", "Restaurando as configura\xC3\xA7\xC3\xB5" "es do jogo"},
      {"The game is open: close it first.", "O jogo est\xC3\xA1 aberto: feche ele antes."},
      {"Changed", "Alteradas"},
      {"Default", "Padr\xC3\xA3o"},
      {"Puts the game's settings (video, sound, the guide's) back to their defaults, for when the game doesn't start after a change. The saves stay.",
       "Volta as configura\xC3\xA7\xC3\xB5" "es do jogo (v\xC3\xAD" "deo, som, as do guia) para o padr\xC3\xA3o, para quando o jogo n\xC3\xA3o abre depois de uma mudan\xC3\xA7" "a. Os saves ficam."},
      {"If it closes as it starts after a change in the guide's Video, Reset game settings in System puts the settings back.",
       "Se ele fecha ao abrir depois de uma mudan\xC3\xA7" "a no V\xC3\xAD" "deo do guia, Restaurar ajustes, em Sistema, volta as configura\xC3\xA7\xC3\xB5" "es."},
      {"Building from scratch", "Compilando do zero"},
      {"Deletes CMake's cache, the compiled files and the generated code, and builds again as after "
       "a clean install. The saves stay.",
       "Apaga o cache do CMake, os arquivos compilados e o código gerado, e compila de novo como numa "
       "instalação limpa. Os saves ficam."},
      {"Saves a file with your PC's details and the latest logs, and opens a new issue on GitHub to attach it to.",
       "Salva um arquivo com os dados do seu PC e os últimos registros, e abre uma issue nova no GitHub para "
       "anexar."},
      {"Report problem", "Avisar do problema"},
      {"Making a report", "Montando o relatório"},
      {"The game closed with an error", "O jogo fechou com um erro"},
      {"It closed with code 0x%08X.", "Ele fechou com o código 0x%08X."},
      {"Its log says what happened: Y makes a report with it.",
       "O registro dele diz o que aconteceu: o Y monta um relatório com ele."},
      {"less than a minute left", "falta menos de um minuto"},
      {"about a minute left", "falta mais ou menos um minuto"},
      {"about %d min left", "faltam uns %d min"},
      {"about %d h %02d min left", "faltam umas %d h %02d min"},
      {"Looking for packages", "Procurando os pacotes"},
      {"Building", "Compilando"},
      {"Nothing found here.", "Nada encontrado aqui."},
      {"The game", "O jogo"},
      {"A profile", "Um perfil"},
      {"The console's system update", "A atualização do sistema do console"},
      {"The avatar parts", "As peças de avatar"},
      {"The game's XEX", "O XEX do jogo"},
      {"No profile yet", "Nenhum perfil ainda"},
      {"Who plays: pick one when the game starts. See their avatars here.",
       "Quem joga: escolha um quando o jogo abrir. Veja os avatares deles aqui."},
      {"The avatar parts come from the system update 17559 (the USB one, $SystemUpdate), and your avatar "
       "from your profile (Content\\E000...\\FFFE07D1\\00010000). See it in 3D here.",
       "As peças de avatar vêm da atualização do sistema 17559 (a de USB, $SystemUpdate), e o seu avatar, "
       "do seu perfil (Content\\E000...\\FFFE07D1\\00010000). Veja ele em 3D aqui."},
      {"Avatar", "Avatar"},
      {"Your avatar", "Seu avatar"},
      {"Wave", "Acenar"},
      {"Profile", "Perfil"},
      {"Profile %d of %d", "Perfil %d de %d"},
      {"Turn it: drag it, or the stick, or the arrows.",
       "Para girar: arraste, ou use o analógico, ou as setas."},
      {"Closer: the wheel, the triggers, or up and down.",
       "Para chegar perto: a roda do mouse, os gatilhos, ou cima e baixo."},
      {"Putting the avatar together...", "Montando o avatar..."},
      {"Try on", "Experimentar"},
      {"Prepare", "Preparar"},
      {"Preparing the game's files", "Preparando os arquivos do jogo"},
      {"Profile's gamertag", "Gamertag do perfil"},
      {"Type it to import the profile, or leave it empty to skip it.",
       "Digite para importar o perfil, ou deixe vazio para pular."},
      {"Take off", "Tirar"},
      {"Awarded by the game", "Prêmios do jogo"},
      {"This avatar can't be drawn: its parts aren't all in the avatar parts.",
       "Esse avatar não pôde ser desenhado: nem todas as peças dele estão nas peças de avatar."},
  };
  if (portuguese_) {
    if (auto it = kPortuguese.find(en); it != kPortuguese.end()) {
      return it->second;
    }
  }
  return en;
}

App::App(SDL_Window* window, const dcc::ui::Fonts& fonts, Setup setup, std::string setup_error)
    : window_(window), fonts_(fonts), setup_(std::move(setup)), setup_error_(std::move(setup_error)) {
  portuguese_ = setup_.lang == "pt";
  opened_at_ = Now();
  if (setup_error_.empty()) {
    sounds_ = std::make_unique<Sounds>(setup_.root / "sounds");
    sounds_->Play(Sound::kOpen);
    Refresh();
    update_run_ = std::make_unique<Run>(setup_, std::vector<std::string>{"update"});
  }
  Build();
}

App::~App() {
  if (game_) {
    SDL_DestroyProcess(game_);  // only the launcher's hold on it: the game runs on
  }
}

// Asks the script again what is ready.
void App::Refresh() {
  if (!setup_error_.empty()) {
    return;
  }
  status_run_ = std::make_unique<Run>(setup_, std::vector<std::string>{"status"});
  toolchain_run_ = std::make_unique<Run>(setup_, std::vector<std::string>{"toolchain"});
}

// The channels' tiles, from what the script said.
void App::Build() {
  auto ready = [&](const char* key) { return status_[key].boolean(); };
  auto count = [&](const char* key) { return int(status_[key].number()); };
  const bool known = !status_.is_null();
  const bool tools_known = !toolchain_.is_null();
  auto state = [&](bool done, bool needed) {
    return !known ? State::kNone : done ? State::kReady : needed ? State::kMissing : State::kOptional;
  };
  auto said = [&](bool done, const char* yes, const char* no) {
    return !known ? std::string() : std::string(done ? yes : no);
  };

  Channel& play = channels_[kPlay];
  play.title = T("Play");
  play.tiles.clear();
  // After an update the build is of the old version: it has to be built again first.
  const bool outdated = ready("outdated");
  const bool built = ready("built") && !outdated;
  play.tiles.push_back({"Doritos Crash Course", known && !built ? T("Build it first") : T("Play"),
                        known && outdated ? T("nacho-recomp was updated: build it again in the Build channel.")
                        : known && !built ? T("The game isn't built yet: build it in the Build channel.")
                                          : T("Starts the game."),
                        Do::kPlay, Pictogram::kPlay, Look::kGame, State::kNone, known && !built});
  const size_t profiles = status_["profiles"].size();
  const bool avatars = ready("avatar_parts");
  play.tiles.push_back({T("Profiles"),
                        !known ? "" : profiles ? std::to_string(profiles) : T("No profile yet"),
                        avatars ? T("Who plays: pick one when the game starts. See their avatars here.")
                                : T("Who plays: pick one when the game starts."),
                        avatars ? Do::kAvatars : Do::kNothing, Pictogram::kPerson});
  play.tiles.back().art = Art::kProfiles;
  play.tiles.push_back({T("Game folder"), "", T("Opens the port's folder: the game's files, saves and logs."),
                        Do::kOpenFolder, Pictogram::kFolder});

  Channel& files = channels_[kFiles];
  files.title = T("Game files");
  files.tiles.clear();
  files.tiles.push_back({T("Look in a folder"), "",
                         T("Pick your console's drive, a USB stick or a folder: the launcher finds the packages in it. Only the game "
                           "is needed; the others add to it."),
                         Do::kSearch, Pictogram::kFolder, Look::kAction});
  const bool game = ready("game");
  files.tiles.push_back({"Doritos Crash Course", said(game, T("Extracted"), T("Missing")),
                         T("The game's Xbox Live Arcade package, from Content\\0000000000000000\\58410A71\\000D0000 on your "
                           "console. Needed."), Do::kNothing,
                         Pictogram::kDisc, Look::kStatus, state(game, true)});
  // Which one: the version default.xex is now.
  const std::string& version = status_["xex_version"].text();
  char applied[64];
  std::snprintf(applied, sizeof(applied), T("Applied: %s"), version.c_str());
  files.tiles.push_back({T("Title update"),
                         said(ready("title_update"), version.empty() ? T("Applied") : applied, T("Not there")),
                         T("There are two: the second (0.0.2.2) adds the City Lights achievements, both the avatar awards. "
                           "The launcher takes the most recent. They are in Content\\0000000000000000\\58410A71\\000B0000."),
                         Do::kNothing,
                         Pictogram::kRefresh, Look::kStatus, state(ready("title_update"), false)});
  files.tiles.push_back({T("City Lights DLC"), said(ready("dlc"), T("Installed"), T("Not there")),
                         T("London and Vegas, from Content\\0000000000000000\\58410A71\\00000002. Needs the title update."), Do::kNothing,
                         Pictogram::kDisc, Look::kStatus, state(ready("dlc"), false)});
  files.tiles.push_back({T("Avatars"), said(avatars, T("Ready"), T("Not there")),
                         avatars ? T("The avatar parts come from the system update 17559 (the USB one, $SystemUpdate), and your avatar "
                                     "from your profile (Content\\E000...\\FFFE07D1\\00010000). See it in 3D here.")
                                 : T("The avatar parts come from the system update 17559 (the USB one, $SystemUpdate), and your avatar "
                                     "from your profile (Content\\E000...\\FFFE07D1\\00010000)."),
                         avatars ? Do::kAvatars : Do::kNothing, Pictogram::kShirt, Look::kStatus,
                         state(avatars, false)});
  files.tiles.back().art = Art::kAvatar;
  files.tiles.push_back({T("Guide sounds"),
                         !known ? "" : count("sounds") ? std::to_string(count("sounds")) : T("Not there"),
                         T("The console's guide sounds, from the system update 17559 ($SystemUpdate)."), Do::kNothing,
                         Pictogram::kPlay, Look::kStatus, state(count("sounds") > 0, false)});
  files.tiles.push_back({T("Gamer pictures"),
                         !known ? "" : count("gamerpics") ? std::to_string(count("gamerpics")) : T("Not there"),
                         T("The pictures every Xbox 360 came with, from the system update 17559 ($SystemUpdate)."),
                         Do::kNothing, Pictogram::kPicture, Look::kStatus,
                         state(count("gamerpics") > 0, false)});
  files.tiles.back().art = Art::kGamerPictures;

  Channel& build = channels_[kBuild];
  build.title = T("Build");
  build.tiles.clear();
  const bool tools = toolchain_["ok"].boolean();
  const bool can_build = !known || !tools_known || (game && tools);
  build.tiles.push_back({T("Build now"), outdated ? T("Updated") : said(built, T("Ready"), ""),
                         !can_build  ? T("Needs the game's files and the compiler first.")
                         : outdated  ? T("nacho-recomp was updated: this builds the game again from scratch, "
                                         "which takes as long as the first build. The saves stay.")
                                     : T("Turns the game into a PC program. The first time takes a few minutes."),
                         Do::kBuild, Pictogram::kHammer, Look::kAction, State::kNone, !can_build});
  build.tiles.push_back({T("Build from scratch"), "",
                         T("Deletes CMake's cache, the compiled files and the generated code, and builds again as after "
                           "a clean install. The saves stay."),
                         Do::kCleanBuild, Pictogram::kRefresh, Look::kAction, State::kNone, !can_build});
  // What's missing of them, A gets from Microsoft's installer.
  const bool get_tools = tools_known && !tools;
  const Do get = get_tools ? Do::kInstallCompiler : Do::kNothing;
  const char* getting = T("Missing: A opens Microsoft's installer with C++ and Clang already selected.");
  const std::string& clang = toolchain_["clang"]["version"].text();
  build.tiles.push_back({T("Compiler"),
                         !tools_known ? "" : clang.empty() ? T("Missing") : "Clang " + clang,
                         get_tools ? getting : T("Visual Studio with C++ and Clang 20 or newer."), get,
                         Pictogram::kGear, Look::kStatus,
                         !tools_known ? State::kNone : tools ? State::kReady : State::kMissing});
  const std::string& cmake = toolchain_["cmake"]["version"].text();
  const std::string& ninja = toolchain_["ninja"]["version"].text();
  build.tiles.push_back({"CMake, Ninja",
                         !tools_known ? "" : cmake.empty() || ninja.empty() ? T("Missing")
                                                                            : cmake + ", " + ninja,
                         get_tools ? getting : T("CMake and Ninja, which come with Visual Studio."), get,
                         Pictogram::kGear, Look::kStatus,
                         !tools_known ? State::kNone
                                      : cmake.empty() || ninja.empty() ? State::kMissing : State::kReady});
  build.tiles.push_back({"ReXGlue SDK", said(ready("sdk"), T("Ready"), T("Missing")),
                         T("The library the port is built on, with the port's patches."),
                         Do::kNothing, Pictogram::kDisc, Look::kStatus, state(ready("sdk"), true)});

  Channel& system = channels_[kSystem];
  system.title = T("System");
  system.tiles.clear();
  system.tiles.push_back({T("About"), std::string("nacho-recomp ") + NACHO_VERSION,
                          Utf8(setup_.root), Do::kNothing, Pictogram::kGear});
  {
    // A new version: A downloads its installer, which puts it in this folder once the launcher
    // closes. A copy of the repository is updated with git instead.
    Tile tile{T("Update"), "", "", Do::kNothing, Pictogram::kRefresh};
    const bool newer = update_["newer"].boolean();
    const std::string& latest = update_["latest"].text();
    if (update_run_) {
      tile.status = T("Looking...");
      tile.caption = T("Looking on GitHub for a new version.");
    } else if (update_failed_ || update_.is_null()) {
      tile.status = T("Couldn't look");
      tile.caption = T("GitHub didn't answer: A looks again.");
      tile.action = Do::kCheckUpdate;
    } else if (newer && update_["git"].boolean()) {
      tile.status = latest;
      tile.caption = T("There is a new version. This folder is a copy of the repository: update it with git pull.");
      tile.action = Do::kOpenRelease;
      tile.state = State::kOptional;
    } else if (newer && update_["installer"].boolean()) {
      char text[64];
      std::snprintf(text, sizeof(text), T("New: %s"), latest.c_str());
      tile.status = text;
      tile.caption = T("A new version is out: A downloads its installer, and the launcher closes for it to "
                       "install. The game's files, the profiles and the saves stay.");
      tile.action = Do::kUpdate;
      tile.state = State::kMissing;
    } else if (newer) {
      tile.status = latest;
      tile.caption = T("A new version is out: A opens its page.");
      tile.action = Do::kOpenRelease;
      tile.state = State::kOptional;
    } else {
      tile.status = T("Up to date");
      tile.caption = T("This is the newest version. A opens the releases' page.");
      tile.action = Do::kOpenRelease;
      tile.state = State::kReady;
    }
    system.tiles.push_back(std::move(tile));
  }
  system.tiles.push_back({T("Log"), "", T("What the launcher's commands said, to see what went wrong."),
                          Do::kShowLog, Pictogram::kPage});
  system.tiles.push_back({T("Report a problem"), "",
                          T("Saves a file with your PC's details and the latest logs, and opens a new issue on GitHub to attach it to."),
                          Do::kReport, Pictogram::kAlert});
  system.tiles.push_back({T("Reset game settings"),
                          !known ? "" : status_["settings"].boolean() ? T("Changed") : T("Default"),
                          T("Puts the game's settings (video, sound, the guide's) back to their defaults, for when the "
                            "game doesn't start after a change. The saves stay."),
                          Do::kResetSettings, Pictogram::kRefresh});
  system.tiles.push_back({T("Quit"), "", T("Closes the launcher."), Do::kQuit, Pictogram::kPower});

  for (Channel& channel : channels_) {
    channel.focus = std::clamp(channel.focus, 0, std::max(0, int(channel.tiles.size()) - 1));
  }
  LoadPictures();
}

// The game's picture (the title's tile, from its achievements' metadata) and
// the player's (their gamer picture, or their avatar's).
void App::LoadPictures() {
  const std::string game = status_["title_image"].text();
  if (game != game_picture_path_) {
    game_picture_path_ = game;
    game_picture_ = game.empty() ? nullptr : PngTexture(PathFromUtf8(game));
  }
  const std::string dir = status_["player"]["dir"].text();
  if (dir != player_dir_) {
    player_dir_ = dir;
    player_picture_.reset();
    player_avatar_.reset();
    if (!dir.empty()) {
      const std::filesystem::path folder = PathFromUtf8(dir);
      player_picture_ = PngTexture(folder / "gamerpic.png");
      if (!player_picture_) {
        player_picture_ = AvatarTexture(folder / "avatar.thumb", true);
      }
      player_avatar_ = AvatarTexture(folder / "avatar.thumb", false);
    }
  }
  // Up to four profiles, each with its gamer picture or its avatar's face.
  std::string profiles;
  for (const Json& name : status_["profiles"].items()) {
    profiles += name.text() + "\n";
  }
  if (profiles != profiles_seen_) {
    profiles_seen_ = profiles;
    profile_pictures_.clear();
    for (const Json& name : status_["profiles"].items()) {
      if (profile_pictures_.size() == 4) {
        break;
      }
      const std::filesystem::path folder = setup_.root / "profiles" / PathFromUtf8(name.text());
      auto picture = PngTexture(folder / "gamerpic.png");
      if (!picture) {
        picture = AvatarTexture(folder / "avatar.thumb", true);
      }
      if (picture) {
        profile_pictures_.push_back(std::move(picture));
      }
    }
  }
  // Eight of the console's gamer pictures.
  const int count = int(status_["gamerpics"].number());
  if (count != gamerpics_seen_) {
    gamerpics_seen_ = count;
    gamerpics_.clear();
    std::vector<std::filesystem::path> files;
    std::error_code ec;
    for (const auto& item : std::filesystem::directory_iterator(setup_.root / "gamerpics", ec)) {
      // Not the first of the console's pictures, the Xbox logo: the launcher
      // doesn't wear Microsoft's marks.
      if (item.path().extension() == ".png" &&
          item.path().stem() != "fffe07d10002000000010000") {
        files.push_back(item.path());
      }
    }
    std::sort(files.begin(), files.end());
    for (const auto& file : files) {
      if (gamerpics_.size() == 8) {
        break;
      }
      if (auto picture = PngTexture(file)) {
        gamerpics_.push_back(std::move(picture));
      }
    }
  }
  LoadAvatar();
}

// The player's avatar, for beside the Play channel: their profile's
// manifest.bin, or avatar/manifest.bin when no profile was picked yet.
void App::LoadAvatar() {
  if (!status_["avatar_parts"].boolean()) {
    return;
  }
  avatar_pack_ = setup_.root / "avatar" / "AvatarAssetPack.toc";
  const std::string dir = status_["player"]["dir"].text();
  std::vector<uint8_t> manifest;
  if (!dir.empty()) {
    manifest = ReadFile(PathFromUtf8(dir) / "manifest.bin");
  }
  if (manifest.size() != 1000) {
    manifest = ReadFile(setup_.root / "avatar" / "manifest.bin");
  }
  const int awards = int(status_["avatar_awards"].number());
  if (awards != awards_seen_) {
    const bool rebuild = awards_seen_ >= 0 && home_avatar_.view;
    awards_seen_ = awards;
    if (rebuild && manifest == home_manifest_) {
      home_avatar_.view->Rebuild();  // an item it wears may be among them
    }
  }
  if (manifest.size() != 1000 || manifest == home_manifest_) {
    return;
  }
  home_manifest_ = manifest;
  if (!home_avatar_.view) {
    home_avatar_.view = std::make_unique<AvatarView>();
  }
  home_avatar_.view->Show(avatar_pack_, std::move(manifest));
}

void App::StartTask(const std::string& title, std::vector<std::string> args) {
  if (task_ && task_->running()) {
    return;
  }
  CloseDialog();
  dialog_ = std::make_unique<Dialog>();
  dialog_->command = args.empty() ? "" : args[0];
  dialog_->source = args.size() > 1 ? args[1] : "";
  dialog_->title = title;
  dialog_->step = T("Working...");
  dialog_->started_at = Now();
  log_.push_back("== " + title);
  task_ = std::make_unique<Run>(setup_, args);
}

std::vector<std::string> App::BuildArgs() const {
  if (status_["outdated"].boolean()) {
    return {"build", "--clean"};
  }
  return {"build"};
}

// Starts the installer in the background, into this folder and in the launcher's language, and
// closes the launcher: the installer replaces its files, and offers to open it again at the end.
void App::RunInstaller(const std::string& installer) {
  const std::string dir = "/DIR=" + Utf8(setup_.root);
  const char* lang = portuguese_ ? "/LANG=brazilianportuguese" : "/LANG=english";
  const char* argv[] = {installer.c_str(), dir.c_str(), lang, nullptr};
  SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv);
  SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
  SDL_Process* process = SDL_CreateProcessWithProperties(props);
  SDL_DestroyProperties(props);
  if (!process) {
    dialog_ = std::make_unique<Dialog>();
    dialog_->title = T("Update");
    dialog_->error = std::string(T("The installer didn't start: ")) + SDL_GetError();
    dialog_->lines.push_back(installer);
    dialog_->done = true;
    log_.push_back("!! " + dialog_->error);
    return;
  }
  SDL_DestroyProcess(process);  // only the launcher's hold on it
  log_.push_back("Installer started: " + installer);
  quit_ = true;
}

// A command ended: what A does next, if it worked.
void App::TaskDone() {
  Dialog& d = *dialog_;
  if (!d.ok) {
    return;
  }
  if (d.command == "inspect") {
    for (const Json& item : d.result["items"].items()) {
      d.next = Do::kPrepare;
      if (item["kind"].text() == "profile") {
        d.asks_gamertag = true;
      }
    }
    if (d.asks_gamertag) {
      SDL_StartTextInput(window_);
    }
  } else if (d.command == "prepare") {
    if (d.result["game"].boolean()) {
      d.next = Do::kBuild;
    }
  } else if (d.command == "build") {
    d.next = Do::kPlay;
  } else if (d.command == "update" && !d.result["installer"].text().empty()) {
    d.next = Do::kRunInstaller;
  } else if (d.command == "report") {
    // The folder with the file, then the new issue to attach it to.
    const std::string folder = "file:///" + d.result["folder"].text();
    SDL_OpenURL(folder.c_str());
    SDL_OpenURL(d.result["url"].text().c_str());
  }
}

void App::CloseDialog() {
  if (dialog_ && dialog_->asks_gamertag) {
    SDL_StopTextInput(window_);
  }
  dialog_.reset();
  task_.reset();
}

// A on a dialog that is done: what comes next, or it closes.
void App::DialogNext() {
  Dialog& d = *dialog_;
  const Do next = d.ok ? d.next : Do::kNothing;
  if (sounds_) {
    sounds_->Play(next == Do::kNothing ? Sound::kBack : Sound::kSelect);
  }
  switch (next) {
    case Do::kPrepare: {
      std::vector<std::string> args = {"prepare", d.source};
      if (!d.gamertag.empty()) {
        args.push_back("--gamertag");
        args.push_back(d.gamertag);
      }
      StartTask(T("Preparing the game's files"), std::move(args));
      break;
    }
    case Do::kBuild:
      StartTask(T("Building"), BuildArgs());
      break;
    case Do::kPlay:
      CloseDialog();
      Play();
      break;
    case Do::kRunInstaller: {
      const std::string installer = d.result["installer"].text();
      CloseDialog();
      RunInstaller(installer);
      break;
    }
    default:
      CloseDialog();
      break;
  }
}

// Takes what the commands said.
void App::Pump() {
  WatchGame();
  bool changed = false;
  auto take = [&](std::unique_ptr<Run>& run, Json* into) {
    if (!run) {
      return;
    }
    for (Json& event : run->Take()) {
      if (event["event"].text() == "result") {
        *into = std::move(event);
        changed = true;
      } else if (event["event"].text() == "error") {
        log_.push_back("!! " + event["text"].text());
      }
    }
    if (!run->running()) {
      run.reset();
    }
  };
  take(status_run_, &status_);
  take(toolchain_run_, &toolchain_);
  if (update_run_) {
    take(update_run_, &update_);
    if (!update_run_) {
      update_failed_ = update_.is_null();
      if (update_["newer"].boolean()) {
        log_.push_back("nacho-recomp " + update_["latest"].text() + " is out (this is " + NACHO_VERSION + ")");
      }
      changed = true;
    }
  }
  // The items the game awards, out of the title update, the first time the
  // status says they could be and aren't; then the status again.
  if (!awards_asked_ && status_["awards_package"].boolean() && status_["avatar_parts"].boolean() &&
      status_["avatar_awards"].number() == 0) {
    awards_asked_ = true;
    awards_run_ = std::make_unique<Run>(setup_, std::vector<std::string>{"awards"});
  }
  if (awards_run_) {
    for (Json& event : awards_run_->Take()) {
      if (event["event"].text() == "error") {
        log_.push_back("!! " + event["text"].text());
      } else if (event["event"].text() == "log") {
        log_.push_back(event["text"].text());
      }
    }
    if (!awards_run_->running()) {
      awards_run_.reset();
      Refresh();
    }
  }
  if (task_ && dialog_) {
    for (Json& event : task_->Take()) {
      const std::string& type = event["event"].text();
      if (type == "step") {
        dialog_->step = event["title"].text();
        dialog_->progress = -1.0f;
        dialog_->left = -1.0;  // a new step: no guess yet
        log_.push_back("-- " + dialog_->step);
      } else if (type == "progress") {
        dialog_->progress = float(event["value"].number());
        const Json& left = event["remaining"];
        dialog_->left = left.type() == Json::Type::kNumber ? left.number() : -1.0;
        dialog_->left_at = Now();
        if (!event["text"].text().empty()) {
          dialog_->lines.push_back(event["text"].text());
        }
      } else if (type == "log") {
        dialog_->lines.push_back(event["text"].text());
        log_.push_back(event["text"].text());
      } else if (type == "error") {
        dialog_->error = event["text"].text();
        log_.push_back("!! " + dialog_->error);
      } else if (type == "result") {
        dialog_->result = std::move(event);
      }
    }
    if (dialog_->lines.size() > 200) {
      dialog_->lines.erase(dialog_->lines.begin(), dialog_->lines.end() - 200);
    }
    if (!task_->running() && !dialog_->done) {
      dialog_->done = true;
      dialog_->ended_at = Now();
      dialog_->ok = task_->ok();
      if (dialog_->ok) {
        dialog_->progress = 1.0f;
      }
      TaskDone();
      if (sounds_) {
        sounds_->Play(dialog_->ok ? Sound::kNotify : Sound::kInactive);
      }
      Refresh();  // what changed
    }
  }
  if (changed) {
    Build();
  }
  std::string picked;
  {
    std::lock_guard lock(picked_mutex_);
    picked.swap(picked_);
  }
  if (!picked.empty()) {
    LookIn(picked);
  }
}

void App::LookIn(const std::string& path) {
  if (!setup_error_.empty() || (task_ && task_->running())) {
    return;
  }
  StartTask(T("Looking for packages"), {"inspect", path});
}

// --- Input -------------------------------------------------------------------------

void App::OnEvent(const SDL_Event& event) {
  // Back from another window (Microsoft's installer, say) with the compiler
  // missing: look again.
  if (event.type == SDL_EVENT_WINDOW_FOCUS_GAINED && !toolchain_.is_null() && !toolchain_["ok"].boolean() &&
      !(task_ && task_->running())) {
    Refresh();
  }
  if (avatars_ && avatars_->closed_at < 0.0 && event.type != SDL_EVENT_GAMEPAD_ADDED) {
    AvatarEvent(event);
    return;
  }
  // The gamertag being typed: letters, digits and spaces, 15 at most, a
  // letter first; Backspace takes one back, and Space types a space.
  if (dialog_ && dialog_->done && dialog_->asks_gamertag) {
    std::string& tag = dialog_->gamertag;
    if (event.type == SDL_EVENT_TEXT_INPUT) {
      for (const char* c = event.text.text; *c; ++c) {
        const bool letter = std::isalpha(uint8_t(*c)) && uint8_t(*c) < 0x80;
        const bool other = std::isdigit(uint8_t(*c)) || *c == ' ';
        if (tag.size() < 15 && (letter || (other && !tag.empty()))) {
          tag += *c;
        }
      }
      return;
    }
    if (event.type == SDL_EVENT_KEY_DOWN &&
        (event.key.key == SDLK_BACKSPACE || event.key.key == SDLK_SPACE)) {
      if (event.key.key == SDLK_BACKSPACE && !tag.empty()) {
        tag.pop_back();
      }
      return;
    }
  }
  switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      switch (event.key.key) {
        case SDLK_UP: ChangeChannel(-1); break;
        case SDLK_DOWN: ChangeChannel(1); break;
        case SDLK_LEFT: ChangeTile(-1); break;
        case SDLK_RIGHT: ChangeTile(1); break;
        case SDLK_PAGEUP: ChangeChannel(-1); break;
        case SDLK_PAGEDOWN: case SDLK_TAB: ChangeChannel(1); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: Activate(); break;
        case SDLK_ESCAPE: case SDLK_BACKSPACE: Back(); break;
        case SDLK_Y:
          if (dialog_ && CanReport(*dialog_)) {
            ReportProblem();
          }
          break;
        default: break;
      }
      break;
    case SDL_EVENT_GAMEPAD_ADDED:
      SDL_OpenGamepad(event.gdevice.which);
      break;
    case SDL_EVENT_DROP_FILE:
      if (event.drop.data) {
        LookIn(event.drop.data);
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
      auto hold = [&](int x, int y) {
        held_x_ = x;
        held_y_ = y;
        next_repeat_ = Now() + 0.35;
      };
      switch (event.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: ChangeChannel(-1); hold(0, -1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_DOWN: ChangeChannel(1); hold(0, 1); break;
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: ChangeTile(-1); hold(-1, 0); break;
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: ChangeTile(1); hold(1, 0); break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: ChangeChannel(-1); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: ChangeChannel(1); break;
        case SDL_GAMEPAD_BUTTON_SOUTH: Activate(); break;
        case SDL_GAMEPAD_BUTTON_EAST: Back(); break;
        case SDL_GAMEPAD_BUTTON_NORTH:
          if (dialog_ && CanReport(*dialog_)) {
            ReportProblem();
          }
          break;
        default: break;
      }
      break;
    }
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
      switch (event.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_DPAD_UP: case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
        case SDL_GAMEPAD_BUTTON_DPAD_LEFT: case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
          held_x_ = held_y_ = 0;
          break;
        default: break;
      }
      break;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
      // The left stick, as the d-pad.
      const int dir = event.gaxis.value < -16000 ? -1 : event.gaxis.value > 16000 ? 1 : 0;
      if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY && dir != held_y_) {
        if (dir) {
          ChangeChannel(dir);
          next_repeat_ = Now() + 0.35;
        }
        held_y_ = dir;
      } else if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX && dir != held_x_) {
        if (dir) {
          ChangeTile(dir);
          next_repeat_ = Now() + 0.35;
        }
        held_x_ = dir;
      }
      break;
    }
    default:
      break;
  }
}

// A held direction repeats, quicker after the first.
void App::Repeat() {
  if ((held_x_ || held_y_) && Now() >= next_repeat_) {
    if (held_y_) {
      ChangeChannel(held_y_);
    } else {
      ChangeTile(held_x_);
    }
    next_repeat_ = Now() + 0.12;
  }
}

void App::ChangeChannel(int dir) {
  if (dialog_) {
    return;
  }
  const int next = channel_ + dir;
  if (next < 0 || next >= kChannelCount) {
    return;
  }
  channel_ = next;
  if (sounds_) {
    sounds_->Play(Sound::kBladeSwitch);
  }
}

void App::ChangeTile(int dir) {
  if (dialog_) {
    return;
  }
  Channel& channel = channels_[channel_];
  const int next = channel.focus + dir;
  if (next < 0 || next >= int(channel.tiles.size())) {
    return;
  }
  channel.focus = next;
  if (sounds_) {
    sounds_->Play(Sound::kFocus);
  }
}

void App::Activate() {
  if (dialog_) {
    if (dialog_->done) {
      DialogNext();
    }
    return;
  }
  Channel& channel = channels_[channel_];
  if (channel.tiles.empty()) {
    return;
  }
  const Tile& tile = channel.tiles[size_t(channel.focus)];
  if (tile.dim || tile.action == Do::kNothing) {
    if (sounds_) {
      sounds_->Play(Sound::kInactive);
    }
    return;
  }
  if (sounds_) {
    sounds_->Play(Sound::kSelect);
  }
  switch (tile.action) {
    case Do::kPlay: Play(); break;
    case Do::kBuild: StartTask(T("Building"), BuildArgs()); break;
    case Do::kUpdate:
      if (game_) {
        CloseDialog();
        dialog_ = std::make_unique<Dialog>();
        dialog_->title = T("Update");
        dialog_->error = T("The game is open: close it first.");
        dialog_->done = true;
        break;
      }
      StartTask(T("Downloading the new version"), {"update", "--install"});
      break;
    case Do::kCheckUpdate:
      update_failed_ = false;
      update_ = Json();
      update_run_ = std::make_unique<Run>(setup_, std::vector<std::string>{"update"});
      Build();
      break;
    case Do::kOpenRelease: {
      const std::string& page = update_["page"].text();
      SDL_OpenURL(page.empty() ? "https://github.com/Otakinho-Radiscal/Nacho-recomp/releases" : page.c_str());
      break;
    }
    case Do::kOpenFolder: {
      const std::string url = "file:///" + Utf8(setup_.root);
      SDL_OpenURL(url.c_str());
      break;
    }
    case Do::kQuit: quit_ = true; break;
    case Do::kSearch: PickFolder(); break;
    case Do::kAvatars: OpenAvatars(); break;
    case Do::kReport: ReportProblem(); break;
    case Do::kInstallCompiler: StartTask(T("Getting the compiler"), {"compiler"}); break;
    case Do::kCleanBuild: StartTask(T("Building from scratch"), {"build", "--clean"}); break;
    case Do::kResetSettings:
      if (game_) {
        // It would save them again: the guide writes dcc.toml.
        CloseDialog();
        dialog_ = std::make_unique<Dialog>();
        dialog_->title = T("Reset game settings");
        dialog_->error = T("The game is open: close it first.");
        dialog_->done = true;
        break;
      }
      StartTask(T("Resetting the game's settings"), {"reset-settings"});
      break;
    case Do::kShowLog: {
      dialog_ = std::make_unique<Dialog>();
      dialog_->title = T("Everything the commands said");
      dialog_->lines = log_;
      dialog_->done = dialog_->ok = true;
      break;
    }
    default: break;
  }
}

// B: cancels what is running, closes a dialog, or goes back to the first tile
// and then the first channel.
void App::Back() {
  if (dialog_) {
    if (!dialog_->done && task_) {
      task_->Cancel();
      return;
    }
    CloseDialog();
    if (sounds_) {
      sounds_->Play(Sound::kBack);
    }
    return;
  }
  Channel& channel = channels_[channel_];
  if (channel.focus > 0) {
    channel.focus = 0;
  } else if (channel_ != kPlay) {
    channel_ = kPlay;
  } else {
    return;
  }
  if (sounds_) {
    sounds_->Play(Sound::kBack);
  }
}

void App::PickFolder() {
  SDL_ShowOpenFolderDialog(
      [](void* user, const char* const* list, int) {
        if (list && list[0]) {
          App* app = static_cast<App*>(user);
          std::lock_guard lock(app->picked_mutex_);
          app->picked_ = list[0];
        }
      },
      this, window_, nullptr, false);
}

// Starts the game as the README's "Play" says: from the port's folder, with
// the game's files in assets/.
void App::Play() {
  const std::string exe = status_["exe"].text();
  if (exe.empty()) {
    return;
  }
  if (game_) {
    return;  // it's running
  }
  const std::string cwd = Utf8(setup_.root);
  const char* argv[] = {exe.c_str(), "--title.game_root=assets", nullptr};
  SDL_PropertiesID props = SDL_CreateProperties();
  SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv);
  SDL_SetStringProperty(props, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, cwd.c_str());
  // Not in the background, so how it ended can be read (WatchGame). It has
  // no console and writes its log to a file, so nothing of it is read here.
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_NULL);
  SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
  game_ = SDL_CreateProcessWithProperties(props);
  SDL_DestroyProperties(props);
  if (!game_) {
    log_.push_back(std::string("!! ") + SDL_GetError());
    return;
  }
  log_.push_back("== Doritos Crash Course");
  SDL_MinimizeWindow(window_);
}

void App::WatchGame() {
  int code = 0;
  if (!game_ || !SDL_WaitProcess(game_, false, &code)) {
    return;
  }
  SDL_DestroyProcess(game_);
  game_ = nullptr;
  if (code == 0) {
    return;
  }
  // A crash ends it with the exception's code (0xC0000005 and such).
  char text[96];
  std::snprintf(text, sizeof(text), T("It closed with code 0x%08X."), unsigned(code));
  log_.push_back(std::string("!! ") + text);
  if (task_ && task_->running()) {
    return;  // a command is in front: the log has it
  }
  if (avatars_) {
    CloseAvatars();
  }
  CloseDialog();
  dialog_ = std::make_unique<Dialog>();
  dialog_->command = "play";
  dialog_->title = T("The game closed with an error");
  dialog_->error = text;
  dialog_->lines = {T("Its log says what happened: Y makes a report with it."),
                    T("If it closes as it starts after a change in the guide's Video, Reset game settings in "
                      "System puts the settings back.")};
  dialog_->done = true;
  SDL_RestoreWindow(window_);
  SDL_RaiseWindow(window_);
  if (sounds_) {
    sounds_->Play(Sound::kInactive);
  }
}

bool App::CanReport(const Dialog& d) {
  return d.done && !d.ok && d.command != "report" && !d.error.empty();
}

void App::ReportProblem() {
  if (task_ && task_->running()) {
    return;
  }
  std::vector<std::string> args = {"report", std::string("--version=") + NACHO_VERSION};
  if (dialog_ && CanReport(*dialog_)) {
    if (sounds_) {
      sounds_->Play(Sound::kSelect);
    }
    args.push_back("--failed=" + dialog_->command);
    args.push_back("--error=" + dialog_->error);
  }
  WriteLauncherLog();
  StartTask(T("Making a report"), std::move(args));
}

// What System -> Log shows, for the report: logs/launcher.log.
void App::WriteLauncherLog() const {
  const std::filesystem::path folder = setup_.root / "logs";
  std::error_code ec;
  std::filesystem::create_directories(folder, ec);
  std::ofstream out(folder / "launcher.log", std::ios::binary);
  out << "nacho-launcher " << NACHO_VERSION << "\n";
  for (const std::string& line : log_) {
    out << line << "\n";
  }
}

void App::Mouse() {
  const ImGuiIO& io = ImGui::GetIO();
  const ImVec2 m = io.MousePos;
  const bool moved = m.x != last_mouse_.x || m.y != last_mouse_.y;
  last_mouse_ = m;
  if (avatars_) {
    return;  // AvatarInput
  }
  auto inside = [&](const ImVec4& r) { return m.x >= r.x && m.x < r.z && m.y >= r.y && m.y < r.w; };
  // A click on a button the legend or the dialog shows is that button (last
  // frame's, as drawn; the dialog's are drawn last, over the legend).
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    // Under a dialog, only its own.
    const auto first = hint_rects_.begin() + std::ptrdiff_t(dialog_ ? std::min(dialog_hints_, hint_rects_.size()) : 0);
    for (auto it = hint_rects_.rbegin(); it != std::make_reverse_iterator(first); ++it) {
      if (inside(it->second) && (it->first == 'A' || it->first == 'B' || it->first == 'Y')) {
        if (it->first == 'A') {
          Activate();
        } else if (it->first == 'B') {
          Back();
        } else if (dialog_ && CanReport(*dialog_)) {
          ReportProblem();
        }
        return;
      }
    }
  }
  if (dialog_) {
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
      Back();
    }
    return;
  }
  for (const auto& [id, r] : channel_rects_) {
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && inside(r)) {
      ChangeChannel(id - channel_);
      return;
    }
  }
  // The player's avatar beside the Play channel opens the avatars screen.
  if (channel_ == kPlay && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && inside(home_rect_)) {
    if (sounds_) {
      sounds_->Play(Sound::kSelect);
    }
    OpenAvatars();
    return;
  }
  Channel& channel = channels_[channel_];
  // The nearest tile first: the list is drawn back to front.
  for (auto it = tile_rects_.rbegin(); it != tile_rects_.rend(); ++it) {
    if (!inside(it->second)) {
      continue;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
      if (channel.focus == it->first) {
        Activate();
      } else {
        ChangeTile(it->first - channel.focus);
      }
      return;
    }
    break;
  }
  (void)moved;
  if (io.MouseWheel != 0.0f) {
    ChangeChannel(io.MouseWheel > 0 ? -1 : 1);
  }
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
    Back();
  }
}

// --- The avatars ------------------------------------------------------------------

namespace {

// How far the hand is up |since| seconds after a wave began: up, a couple of
// seconds of waving, down.
double WaveAt(double since) {
  if (since < 0.0 || since > 2.6) {
    return 0.0;
  }
  const double up = std::min(1.0, since / 0.35), down = std::clamp((2.6 - since) / 0.4, 0.0, 1.0);
  const double t = std::min(up, down);
  return t * t * (3.0 - 2.0 * t);
}

// Where the camera looks at |zoom| (see ConsoleAvatarCamera) for an avatar
// |height| metres tall: the middle at first, then, closer, high enough that
// the top of the head stays in the picture, down to the face.
double FocusFor(double zoom, double height) {
  if (zoom <= 1.01 || height <= 0.0) {
    return 0.5;
  }
  // The renderer frames a room at least 1.62 m tall, 4% to spare, and moves
  // its centre towards the focus by 1 - 1/zoom.
  const double room = std::max(1.62, height), middle = room * 0.52;
  const double half = room * 1.04 / 0.96 / 2.0 / zoom;  // half the picture, in metres
  const double centre = height + room * 0.04 - half;
  const double focus = middle + (centre - middle) / (1.0 - 1.0 / zoom);
  return std::clamp(focus / height, 0.5, 1.0);
}

// The most pixels an avatar is drawn with, for the CPU to keep up: past it,
// the picture is drawn smaller and stretched.
constexpr float kAvatarPixels = 420000.0f;
constexpr int kAvatarTexture = 1024;

}  // namespace

// Every profile with an avatar, the player first in line.
void App::OpenAvatars() {
  if (avatar_pack_.empty() || avatars_) {
    return;
  }
  auto screen = std::make_unique<AvatarScreen>();
  const std::string player = status_["player"]["dir"].text();
  const std::string player_name = player.empty() ? "" : Utf8(PathFromUtf8(player).filename());
  for (const Json& name : status_["profiles"].items()) {
    const auto manifest = setup_.root / "profiles" / PathFromUtf8(name.text()) / "manifest.bin";
    std::error_code ec;
    if (std::filesystem::file_size(manifest, ec) == 1000) {
      if (name.text() == player_name) {
        screen->index = int(screen->names.size());
      }
      screen->names.push_back(name.text());
      screen->manifests.push_back(manifest);
    }
  }
  if (screen->names.empty()) {
    screen->names.push_back(T("Your avatar"));
    screen->manifests.push_back(setup_.root / "avatar" / "manifest.bin");
  }
  screen->opened_at = Now();
  if (!screen_avatar_.view) {
    screen_avatar_.view = std::make_unique<AvatarView>();
  }
  avatars_ = std::move(screen);
  ShowScreenAvatar();
  held_x_ = held_y_ = 0;
  if (sounds_) {
    sounds_->Play(Sound::kBladeOpen);
  }
}

void App::CloseAvatars() {
  if (avatars_ && avatars_->closed_at < 0.0) {
    avatars_->closed_at = Now();
    if (sounds_) {
      sounds_->Play(Sound::kBack);
    }
  }
}

void App::AvatarProfile(int dir) {
  AvatarScreen& screen = *avatars_;
  const int n = int(screen.names.size());
  if (n < 2) {
    if (sounds_) {
      sounds_->Play(Sound::kInactive);
    }
    return;
  }
  screen.index = (screen.index + dir + n) % n;
  screen.waved_at = -10.0;
  screen.trying = false;
  ShowScreenAvatar();
  if (sounds_) {
    sounds_->Play(Sound::kBladeSwitch);
  }
}

// The profile's avatar on the avatars screen, with the items the game gave it
// on when they are being tried; and those items, for the screen to list. The
// profile's are in its avatar_awards.txt; with no profile, every item there is.
void App::ShowScreenAvatar() {
  AvatarScreen& screen = *avatars_;
  const std::filesystem::path& manifest = screen.manifests[size_t(screen.index)];
  const std::filesystem::path folder = setup_.root / "avatar" / "awards";
  std::map<std::string, std::string> names;
  {
    std::ifstream in(folder / "awards.txt");
    for (std::string line; std::getline(in, line);) {
      if (line.size() > 33) {
        names[line.substr(0, 32)] = line.substr(33);
      }
    }
  }
  std::vector<std::string> owned;
  {
    std::ifstream in(manifest.parent_path() / "avatar_awards.txt");
    for (std::string line; std::getline(in, line);) {
      line.erase(std::remove_if(line.begin(), line.end(), [](char c) { return std::isspace(uint8_t(c)); }),
                 line.end());
      std::transform(line.begin(), line.end(), line.begin(), [](char c) { return char(std::toupper(uint8_t(c))); });
      if (line.size() == 32) {
        owned.push_back(line);
      }
    }
  }
  if (manifest.parent_path().filename() == "avatar") {
    for (const auto& [id, name] : names) {
      owned.push_back(id);
    }
  }
  screen.awards.clear();
  std::vector<std::array<uint8_t, 16>> ids;
  for (const std::string& key : owned) {
    std::error_code ec;
    if (!names.count(key) || !std::filesystem::exists(folder / (key + ".strb"), ec)) {
      continue;
    }
    AwardItem item;
    for (size_t i = 0; i < 16; ++i) {
      item.id[i] = uint8_t(std::stoul(key.substr(i * 2, 2), nullptr, 16));
    }
    item.name = names[key];
    auto& icon = award_icons_[key];
    if (!icon) {
      icon = PngTexture(folder / (key + ".png"));
    }
    item.icon = icon.get();
    ids.push_back(item.id);
    screen.awards.push_back(std::move(item));
  }
  std::vector<uint8_t> bytes = ReadFile(manifest);
  if (screen.trying) {
    bytes = AvatarView::WearItems(avatar_pack_, std::move(bytes), ids);
  }
  screen_avatar_.view->Show(avatar_pack_, std::move(bytes));
}

// Y: the items the game gave the profile, on, or off again.
void App::TryOnAwards() {
  AvatarScreen& screen = *avatars_;
  if (screen.awards.empty()) {
    if (sounds_) {
      sounds_->Play(Sound::kInactive);
    }
    return;
  }
  screen.trying = !screen.trying;
  ShowScreenAvatar();
  if (sounds_) {
    sounds_->Play(screen.trying ? Sound::kSelect : Sound::kBack);
  }
}

// The buttons of the avatars screen; turning and zooming are held, so they
// are read each frame (AvatarInput).
void App::AvatarEvent(const SDL_Event& event) {
  AvatarScreen& screen = *avatars_;
  auto wave = [&] {
    if (Now() - screen.waved_at > 2.2) {
      screen.waved_at = Now();
      if (sounds_) {
        sounds_->Play(Sound::kSelect);
      }
    }
  };
  switch (event.type) {
    case SDL_EVENT_KEY_DOWN:
      switch (event.key.key) {
        case SDLK_ESCAPE: case SDLK_BACKSPACE: CloseAvatars(); break;
        case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: wave(); break;
        case SDLK_TAB: case SDLK_PAGEDOWN: AvatarProfile(1); break;
        case SDLK_PAGEUP: AvatarProfile(-1); break;
        case SDLK_Y: TryOnAwards(); break;
        default: break;
      }
      break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
      switch (event.gbutton.button) {
        case SDL_GAMEPAD_BUTTON_SOUTH: wave(); break;
        case SDL_GAMEPAD_BUTTON_EAST: CloseAvatars(); break;
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: AvatarProfile(-1); break;
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: AvatarProfile(1); break;
        case SDL_GAMEPAD_BUTTON_NORTH: TryOnAwards(); break;
        default: break;
      }
      break;
    default:
      break;
  }
}

// What is held: the arrows, the sticks and the d-pad turn the avatar, up and
// down and the triggers bring it closer; the mouse drags it round (and lets it
// spin on), its wheel zooms, a click waves and the right button goes back.
void App::AvatarInput() {
  AvatarScreen& screen = *avatars_;
  const ImGuiIO& io = ImGui::GetIO();
  const float dt = std::min(io.DeltaTime, 0.1f);
  float turn = 0.0f, closer = 0.0f;
  const bool* keys = SDL_GetKeyboardState(nullptr);
  turn += (keys[SDL_SCANCODE_RIGHT] || keys[SDL_SCANCODE_D] ? 1.0f : 0.0f) -
          (keys[SDL_SCANCODE_LEFT] || keys[SDL_SCANCODE_A] ? 1.0f : 0.0f);
  closer += (keys[SDL_SCANCODE_UP] || keys[SDL_SCANCODE_W] ? 1.0f : 0.0f) -
            (keys[SDL_SCANCODE_DOWN] || keys[SDL_SCANCODE_S] ? 1.0f : 0.0f);
  int count = 0;
  if (SDL_JoystickID* pads = SDL_GetGamepads(&count)) {
    for (int i = 0; i < count; ++i) {
      SDL_Gamepad* pad = SDL_GetGamepadFromID(pads[i]);
      if (!pad) {
        continue;
      }
      auto axis = [&](SDL_GamepadAxis a) {
        const float v = float(SDL_GetGamepadAxis(pad, a)) / 32767.0f;
        return std::fabs(v) < 0.25f ? 0.0f : v;
      };
      turn += axis(SDL_GAMEPAD_AXIS_LEFTX) + axis(SDL_GAMEPAD_AXIS_RIGHTX);
      turn += float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) -
              float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT));
      closer += axis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - axis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
      closer -= axis(SDL_GAMEPAD_AXIS_RIGHTY);
      closer += float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP)) -
                float(SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN));
    }
    SDL_free(pads);
  }
  turn = std::clamp(turn, -1.0f, 1.0f);
  closer = std::clamp(closer, -1.0f, 1.0f);

  // The mouse: dragged, the avatar follows it; let go, it spins on and slows.
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
    screen.dragging = true;
    screen.pressed_at = io.MousePos;
  }
  if (screen.dragging) {
    const float step = io.MouseDelta.x * 0.011f / std::max(1.0f, scale_);
    screen.yaw += step;
    screen.spin = screen.spin * 0.6f + (dt > 0.0f ? step / dt : 0.0f) * 0.4f;
    if (!io.MouseDown[0]) {
      screen.dragging = false;
      const ImVec2 d = {io.MousePos.x - screen.pressed_at.x, io.MousePos.y - screen.pressed_at.y};
      if (d.x * d.x + d.y * d.y < S(6) * S(6)) {
        screen.spin = 0.0f;  // a click: a wave
        if (Now() - screen.waved_at > 2.2) {
          screen.waved_at = Now();
          if (sounds_) {
            sounds_->Play(Sound::kSelect);
          }
        }
      }
    }
  } else if (turn != 0.0f) {
    screen.spin = turn * 2.6f;
  } else {
    screen.spin *= std::exp(-dt * 2.2f);
  }
  if (!screen.dragging) {
    screen.yaw += screen.spin * dt;
  }
  if (screen.yaw > 3.14159f) {
    screen.yaw -= 6.28318f;
  } else if (screen.yaw < -3.14159f) {
    screen.yaw += 6.28318f;
  }
  screen.zoom_to = std::clamp(screen.zoom_to + closer * 1.6f * dt + io.MouseWheel * 0.25f, 1.0f, 3.0f);
  Glide(&screen.zoom, screen.zoom_to, 8.0f);
  if (ImGui::IsMouseClicked(ImGuiMouseButton_Right)) {
    CloseAvatars();
  }
}

bool App::Animate(LiveAvatar& live, float width, float height, const AvatarView::Pose& pose) {
  if (!live.view || live.view->status() != AvatarView::Status::kReady) {
    live.first_at = -1.0;
    live.waiting = false;
    return false;
  }
  if (auto frame = live.view->Take()) {
    live.texture.Reserve(kAvatarTexture, kAvatarTexture);  // once
    live.texture.SetPart(frame->width, frame->height, frame->rgba.data());
    live.size = {float(std::min(frame->width, kAvatarTexture)), float(std::min(frame->height, kAvatarTexture))};
    live.ground = float(frame->ground);
    live.waiting = false;
    if (live.first_at < 0.0) {
      live.first_at = Now();
    }
  }
  // Kept to what the CPU can draw 30 times a second, and to the texture.
  float w = width, h = height;
  if (w * h > kAvatarPixels) {
    const float f = std::sqrt(kAvatarPixels / (w * h));
    w *= f;
    h *= f;
  }
  const float fit = std::min(1.0f, float(kAvatarTexture) / std::max(w, h));
  w *= fit;
  h *= fit;
  const bool focused = SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS;
  const double now = Now();
  if ((!live.waiting || now - live.asked_at > 1.0) && now - live.asked_at >= (focused ? 1.0 / 30.0 : 1.0 / 10.0)) {
    live.view->Request(std::max(8, int(w)), std::max(8, int(h)), pose);
    live.asked_at = now;
    live.waiting = true;
  }
  return live.first_at >= 0.0 && live.texture.ready();
}

// --- Drawing -----------------------------------------------------------------------

void App::Frame() {
  Pump();
  Repeat();
  Mouse();

  const ImGuiIO& io = ImGui::GetIO();
  const ImVec2 size = io.DisplaySize;
  const float open = Ease(float((Now() - opened_at_) / kOpenTime));
  alpha_ = open;
  scale_ = std::min(size.x / 1280.0f, size.y / 720.0f);
  origin_ = {(size.x - 1280.0f * scale_) / 2, (size.y - 720.0f * scale_) / 2};
  Glide(&channel_scroll_, float(channel_), 12.0f);

  ImDrawList* dl = ImGui::GetBackgroundDrawList();
  DrawBackdrop(dl, size);
  if (!setup_error_.empty()) {
    const std::string text = "nacho-recomp: " + setup_error_;
    dl->AddText(fonts_.Get(true), S(22), P(60, 60), C(170, 40, 40), text.c_str(), nullptr,
                S(1160));
    return;
  }
  // The avatars screen comes in over the dashboard, which fades out under it.
  float screen = 0.0f;
  if (avatars_) {
    if (avatars_->closed_at >= 0.0) {
      screen = 1.0f - Ease(float((Now() - avatars_->closed_at) / 0.3));
    } else {
      screen = Ease(float((Now() - avatars_->opened_at) / 0.35));
      AvatarInput();
    }
  }
  alpha_ = open * (1.0f - screen);
  home_rect_ = {0, 0, 0, 0};
  hint_rects_.clear();
  if (alpha_ > 0.01f) {
    DrawHeader(dl);
    DrawChannels(dl);
    DrawLegend(dl);
  }
  if (avatars_) {
    alpha_ = open * screen;
    DrawAvatarScreen(dl);
    if (avatars_->closed_at >= 0.0 && screen <= 0.0f) {
      avatars_.reset();
    }
  }
  alpha_ = open;
  dialog_hints_ = hint_rects_.size();
  if (dialog_) {
    DrawDialog(dl, size);
  }
}

// The dashboard's light: pale grey, brighter at the top, with broad white
// ribbons drifting slowly across.
void App::DrawBackdrop(ImDrawList* dl, ImVec2 size) {
  dcc::ui::GradientRect(dl, {0, 0}, size, dcc::ui::Rgba(236, 238, 240), dcc::ui::Rgba(178, 184, 190), 0);
  dcc::ui::RadialGradient(dl, {size.x * 0.3f, size.y * 0.12f}, {size.x * 0.75f, size.y * 0.55f},
                          dcc::ui::Rgba(255, 255, 255, 0.7f), dcc::ui::Rgba(255, 255, 255, 0.0f));
  const float t = float(Now());
  struct Ribbon {
    float y0, y1, bend, width, speed, alpha;
    bool lime;
  };
  static constexpr Ribbon kRibbons[] = {
      {0.30f, 0.62f, 0.30f, 0.20f, 0.05f, 0.30f, false},
      {0.78f, 0.40f, -0.24f, 0.12f, 0.07f, 0.26f, false},
      {0.95f, 0.70f, 0.18f, 0.16f, 0.04f, 0.22f, false},
      {0.88f, 0.58f, -0.12f, 0.05f, 0.06f, 0.14f, true},
  };
  for (const Ribbon& r : kRibbons) {
    const float wave = std::sin(t * r.speed * 6.2832f) * 0.04f;
    const ImVec2 a = {-size.x * 0.1f, size.y * (r.y0 + wave)};
    const ImVec2 d = {size.x * 1.1f, size.y * (r.y1 - wave)};
    const ImVec2 b = {size.x * 0.35f, size.y * (r.y0 + r.bend)};
    const ImVec2 c = {size.x * 0.65f, size.y * (r.y1 - r.bend + wave)};
    const ImU32 ink = r.lime ? dcc::ui::Rgba(150, 204, 40, r.alpha) : dcc::ui::Rgba(255, 255, 255, r.alpha);
    dl->AddBezierCubic(a, b, c, d, ink, size.y * r.width, 48);
    // A thin bright edge along it.
    dl->AddBezierCubic({a.x, a.y - size.y * r.width * 0.5f}, {b.x, b.y - size.y * r.width * 0.5f},
                       {c.x, c.y - size.y * r.width * 0.5f}, {d.x, d.y - size.y * r.width * 0.5f},
                       dcc::ui::Rgba(255, 255, 255, r.alpha * 1.4f), std::max(1.0f, size.y * 0.002f), 48);
  }
}

// Top left the port's name; top right the player, as the dashboard showed
// who was signed in, and the time.
void App::DrawHeader(ImDrawList* dl) {
  dl->AddText(fonts_.Get(true), S(22), P(kRowX, 26), C(70, 76, 84), "nacho-recomp");
  const float w = fonts_.Measure(true, S(22), "nacho-recomp").x;
  dl->AddText(fonts_.Get(false), S(17), {P(kRowX, 30).x + w + S(10), P(0, 30).y},
              C(118, 124, 132), "Doritos Crash Course");

  const std::string gamertag = status_["player"]["gamertag"].text();
  const std::string clock = Clock();
  const ImVec2 pic1 = P(1188, 78), pic0 = {pic1.x - S(52), pic1.y - S(52)};
  float right = pic1.x;
  if (!gamertag.empty()) {
    dl->AddRectFilled({pic0.x - S(3), pic0.y - S(3)}, {pic1.x + S(3), pic1.y + S(3)},
                      C(255, 255, 255, 0.95f), S(4));
    dl->AddRect({pic0.x - S(3), pic0.y - S(3)}, {pic1.x + S(3), pic1.y + S(3)},
                C(150, 156, 164), S(4), 0, std::max(1.0f, S(1)));
    if (player_picture_ && player_picture_->ready()) {
      dl->AddImageRounded(player_picture_->ref(), pic0, pic1, {0, 0}, {1, 1}, C(255, 255, 255), S(2));
    } else {
      dl->AddRectFilled(pic0, pic1, C(196, 202, 210), S(2));
      dcc::ui::DrawPictogram(dl, Pictogram::kPerson, {(pic0.x + pic1.x) / 2, (pic0.y + pic1.y) / 2},
                             S(40), C(120, 128, 138));
    }
    right = pic0.x - S(14);
    const ImVec2 gs = fonts_.Measure(true, S(22), gamertag.c_str());
    dl->AddText(fonts_.Get(true), S(22), {right - gs.x, pic0.y + S(2)}, C(56, 62, 70), gamertag.c_str());
  }
  const ImVec2 cs = fonts_.Measure(false, S(18), clock.c_str());
  dl->AddText(fonts_.Get(false), S(18), {right - cs.x, pic1.y - cs.y - S(2)}, C(110, 116, 124),
              clock.c_str());
}

// The channels from top to bottom: the one above small and faded, the one in
// front with its name large over its tiles, then the ones below.
void App::DrawChannels(ImDrawList* dl) {
  channel_rects_.clear();
  tile_rects_.clear();
  const float title_y = 120.0f;
  for (int id = 0; id < kChannelCount; ++id) {
    const float d = float(id) - channel_scroll_;  // 0 in front, -1 above, 1 below
    float y = 0.0f, size = 0.0f, fade = 0.0f;
    if (d <= 0.0f) {
      // Above: up and away.
      y = title_y + d * 44.0f;
      size = 46.0f + d * 18.0f;
      fade = std::max(0.0f, 1.0f + d * 0.62f);
    } else {
      // Below the row of tiles, getting smaller.
      const float below = std::min(d, 1.0f);
      y = title_y + below * 368.0f + std::max(0.0f, d - 1.0f) * 44.0f;
      size = 46.0f - below * 14.0f - std::max(0.0f, d - 1.0f) * 4.0f;
      fade = std::max(0.0f, 1.0f - below * 0.45f - std::max(0.0f, d - 1.0f) * 0.25f);
    }
    if (fade <= 0.01f || y < 64.0f) {
      continue;
    }
    const char* title = channels_[id].title.c_str();
    const ImVec2 at = P(kRowX, y);
    const ImVec2 ts = fonts_.Measure(false, S(size), title);
    dl->AddText(fonts_.Get(false), S(size), at, C(64, 70, 78, fade), title);
    if (id != channel_) {
      channel_rects_.push_back({id, ImVec4(at.x, at.y, at.x + ts.x, at.y + ts.y)});
    }
    // The tiles of the channel in front, and of the one leaving.
    if (std::fabs(d) < 1.0f) {
      DrawTiles(dl, channels_[id], d * 300.0f, 1.0f - std::fabs(d));
      if (id == kPlay) {
        DrawHomeAvatar(dl, d * 300.0f, 1.0f - std::fabs(d));
      }
    }
  }
}

// A row of tiles going back into the distance: the focused one at the front,
// each next one smaller, higher and paler; the ones passed slide off to the left.
void App::DrawTiles(ImDrawList* dl, Channel& channel, float shift, float fade) {
  Glide(&channel.scroll, float(channel.focus), 11.0f);
  const bool front = &channel == &channels_[channel_];
  struct Placed {
    int index;
    float x, y, w, h, alpha;
  };
  std::vector<Placed> placed;
  for (int i = 0; i < int(channel.tiles.size()); ++i) {
    const float d = float(i) - channel.scroll;
    Placed p{i, 0, 0, kTileW, kTileH, 1.0f};
    if (d >= 0.0f) {
      const float s = std::pow(kShrink, d);
      p.w = kTileW * s;
      p.h = kTileH * s;
      p.x = kRowX + (kTileW + kTileGap) * (1.0f - s) / (1.0f - kShrink);
      p.y = kRowY + (kTileH - p.h) * 0.3f;
      p.alpha = std::max(0.25f, 1.0f - 0.2f * d);
    } else {
      p.x = kRowX + d * (kTileW + kTileGap);
      p.y = kRowY;
      p.alpha = std::max(0.0f, 1.0f + d * 1.6f);
    }
    p.y += shift;
    p.alpha *= fade;
    if (p.alpha > 0.01f && p.x < 1280.0f) {
      placed.push_back(p);
    }
  }
  // Back to front.
  std::sort(placed.begin(), placed.end(), [](const Placed& a, const Placed& b) { return a.w < b.w; });
  for (const Placed& p : placed) {
    const ImVec2 a = P(p.x, p.y), b = P(p.x + p.w, p.y + p.h);
    const bool focused = front && p.index == channel.focus && fade > 0.5f;
    DrawTile(dl, channel.tiles[size_t(p.index)], a, b, p.alpha, focused);
    if (front) {
      tile_rects_.push_back({p.index, ImVec4(a.x, a.y, b.x, b.y)});
    }
  }
  // Under the row, what the focused tile is.
  if (front && fade > 0.5f && !channel.tiles.empty()) {
    const std::string& caption = channel.tiles[size_t(channel.focus)].caption;
    dl->AddText(fonts_.Get(false), S(19), P(kRowX + 2, kRowY + kTileH + 18 + shift),
                C(76, 82, 90, fade), caption.c_str(), nullptr, S(760));
  }
}

void App::DrawTile(ImDrawList* dl, const Tile& tile, ImVec2 a, ImVec2 b, float fade, bool focused) {
  const float w = b.x - a.x, h = b.y - a.y;
  const float k = w / S(kTileW);  // how far back it is
  const float r = S(6) * k;
  const float saved = alpha_;
  alpha_ *= fade;
  // A soft shadow on the light behind.
  dl->AddRectFilled({a.x + S(3) * k, a.y + S(5) * k}, {b.x + S(3) * k, b.y + S(7) * k},
                    C(40, 50, 60, 0.18f), r);
  if (focused) {
    // A white glow around it.
    for (int i = 3; i >= 1; --i) {
      const float g = S(3.0f * float(i));
      dl->AddRect({a.x - g, a.y - g}, {b.x + g, b.y + g}, C(255, 255, 255, 0.16f * float(4 - i)),
                  r + g, 0, S(3));
    }
  }
  ImU32 top = C(92, 102, 116), bottom = C(50, 58, 70);
  if (tile.look == Look::kAction) {
    top = C(170, 214, 74);
    bottom = C(92, 146, 22);
  } else if (tile.look == Look::kGame) {
    top = C(48, 54, 62);
    bottom = C(20, 24, 30);
  }
  if (tile.dim) {
    top = C(150, 156, 164);
    bottom = C(118, 124, 132);
  }
  dcc::ui::GradientRect(dl, a, b, top, bottom, r);
  // Glass on its top half.
  dl->AddRectFilledMultiColor({a.x + S(1), a.y + S(1)}, {b.x - S(1), a.y + h * 0.45f},
                              C(255, 255, 255, 0.16f), C(255, 255, 255, 0.16f),
                              C(255, 255, 255, 0.02f), C(255, 255, 255, 0.02f));

  // The picture: the game's, on its tile; the player's own, on the tiles
  // about them; or the pictogram.
  const float pad = S(18) * k;
  const ImVec2 mid = {a.x + w / 2, a.y + h * 0.4f};
  const bool art = tile.art != Art::kNone && DrawArt(dl, tile, a, b, k);
  if (tile.look == Look::kGame && game_picture_ && game_picture_->ready()) {
    const float side = h * 0.5f;
    const ImVec2 p0 = {a.x + pad, a.y + pad};
    dl->AddRectFilled({p0.x - S(2) * k, p0.y - S(2) * k}, {p0.x + side + S(2) * k, p0.y + side + S(2) * k},
                      C(255, 255, 255, 0.9f), S(3) * k);
    dl->AddImage(game_picture_->ref(), p0, {p0.x + side, p0.y + side}, {0, 0}, {1, 1}, C(255, 255, 255));
    dcc::ui::DrawPictogram(dl, Pictogram::kPlay, {b.x - pad - h * 0.17f, a.y + pad + side / 2}, h * 0.34f,
                           C(255, 255, 255, 0.95f));
  } else if (!art && tile.pictogram != Pictogram::kNone) {
    dcc::ui::DrawPictogram(dl, tile.pictogram, {mid.x + S(1) * k, mid.y + S(2) * k}, h * 0.36f,
                           C(0, 0, 0, 0.22f));
    dcc::ui::DrawPictogram(dl, tile.pictogram, mid, h * 0.36f, C(255, 255, 255, 0.95f));
  }

  // The name and what it says, at the bottom.
  const float title_size = S(25) * k, status_size = S(18) * k;
  const float text_w = w - pad * 2;
  const std::string title = fonts_.Fit(true, title_size, tile.title, text_w);
  const std::string status = fonts_.Fit(false, status_size, tile.status, text_w);
  float y = b.y - pad - fonts_.Measure(true, title_size, title.c_str()).y;
  if (!status.empty()) {
    y -= fonts_.Measure(false, status_size, status.c_str()).y + S(2) * k;
  }
  dl->AddText(fonts_.Get(true), title_size, {a.x + pad, y + S(1) * k}, C(0, 0, 0, 0.35f), title.c_str());
  dl->AddText(fonts_.Get(true), title_size, {a.x + pad, y}, C(255, 255, 255), title.c_str());
  if (!status.empty()) {
    y += fonts_.Measure(true, title_size, title.c_str()).y + S(2) * k;
    dl->AddText(fonts_.Get(false), status_size, {a.x + pad, y}, C(232, 238, 244, 0.92f), status.c_str());
  }

  // A mark in the corner: ready, missing or optional.
  if (tile.state != State::kNone) {
    const ImVec2 c = {b.x - pad, a.y + pad};
    const float rr = S(11) * k;
    dl->AddCircleFilled({c.x, c.y + S(1) * k}, rr + S(2) * k, C(0, 0, 0, 0.3f), 20);
    if (tile.state == State::kReady) {
      dl->AddCircleFilled(c, rr, C(144, 196, 52), 20);
      dl->PathLineTo({c.x - rr * 0.5f, c.y});
      dl->PathLineTo({c.x - rr * 0.12f, c.y + rr * 0.4f});
      dl->PathLineTo({c.x + rr * 0.55f, c.y - rr * 0.42f});
      dl->PathStroke(C(255, 255, 255), 0, S(2.2f) * k);
    } else if (tile.state == State::kMissing) {
      dl->AddCircleFilled(c, rr, C(226, 132, 36), 20);
      dl->AddLine({c.x, c.y - rr * 0.55f}, {c.x, c.y + rr * 0.12f}, C(255, 255, 255), S(2.4f) * k);
      dl->AddCircleFilled({c.x, c.y + rr * 0.45f}, S(1.5f) * k, C(255, 255, 255), 8);
    } else {
      dl->AddCircleFilled(c, rr, C(150, 158, 168), 20);
      dl->AddLine({c.x - rr * 0.45f, c.y}, {c.x + rr * 0.45f, c.y}, C(255, 255, 255), S(2.2f) * k);
    }
  }
  dl->AddRect(a, b, focused ? C(255, 255, 255) : C(255, 255, 255, 0.35f), r, 0,
              focused ? S(3) : std::max(1.0f, S(1)));
  alpha_ = saved;
}

namespace {

// A point turned by |angle| around |c|.
ImVec2 Turn(ImVec2 c, float dx, float dy, float angle) {
  const float ca = std::cos(angle), sa = std::sin(angle);
  return {c.x + dx * ca - dy * sa, c.y + dx * sa + dy * ca};
}

}  // namespace

// The player's own pictures on the tiles about them: the profiles' pictures,
// the avatar, the console's gamer pictures. False when there are none yet,
// for the tile to show its pictogram.
bool App::DrawArt(ImDrawList* dl, const Tile& tile, ImVec2 a, ImVec2 b, float k) {
  const float w = b.x - a.x, h = b.y - a.y;
  const float pad = S(18) * k;
  const float mid_x = a.x + w / 2;
  // A picture in a white frame, a little turned, with its shadow.
  auto framed = [&](dcc::ui::Texture* texture, ImVec2 p0, float side, float angle) {
    const ImVec2 c = {p0.x + side / 2, p0.y + side / 2};
    const ImVec2 s = {c.x + S(2) * k, c.y + S(4) * k};
    const float f = side / 2 + S(3) * k, half = side / 2;
    dl->AddQuadFilled(Turn(s, -f, -f, angle), Turn(s, f, -f, angle), Turn(s, f, f, angle),
                      Turn(s, -f, f, angle), C(0, 0, 0, 0.25f));
    dl->AddQuadFilled(Turn(c, -f, -f, angle), Turn(c, f, -f, angle), Turn(c, f, f, angle),
                      Turn(c, -f, f, angle), C(255, 255, 255, 0.97f));
    dl->AddImageQuad(texture->ref(), Turn(c, -half, -half, angle), Turn(c, half, -half, angle),
                     Turn(c, half, half, angle), Turn(c, -half, half, angle), {0, 0}, {1, 0}, {1, 1},
                     {0, 1}, C(255, 255, 255));
  };

  dl->PushClipRect(a, b, true);
  bool drew = false;
  switch (tile.art) {
    case Art::kProfiles: {
      // Their pictures, fanned out like photos on a table.
      const int n = int(profile_pictures_.size());
      const float side = h * 0.4f;
      for (int i = 0; i < n; ++i) {
        const float off = float(i) - float(n - 1) / 2.0f;
        const ImVec2 p0 = {mid_x - side / 2 + off * side * 0.66f, a.y + pad * 0.9f + std::fabs(off) * S(4) * k};
        framed(profile_pictures_[size_t(i)].get(), p0, side, off * 0.13f);
      }
      drew = n > 0;
      break;
    }
    case Art::kAvatar: {
      // The whole avatar, standing in the tile.
      if (!player_avatar_ || !player_avatar_->ready()) {
        break;
      }
      const float ih = h * 0.64f;
      const float iw = ih * float(player_avatar_->width()) / float(std::max(1, player_avatar_->height()));
      const ImVec2 p0 = {mid_x - iw / 2, a.y + S(4) * k};
      dl->AddImage(player_avatar_->ref(), p0, {p0.x + iw, p0.y + ih}, {0, 0}, {1, 1}, C(255, 255, 255));
      drew = true;
      break;
    }
    case Art::kGamerPictures: {
      // The console's pictures in two rows.
      const float side = std::min((w - pad * 2) / 4.4f, h * 0.27f);
      const float gap = side * 0.1f;
      for (size_t i = 0; i < gamerpics_.size(); ++i) {
        const ImVec2 p0 = {a.x + pad + float(i % 4) * (side + gap), a.y + pad * 0.8f + float(i / 4) * (side + gap)};
        dl->AddRectFilled({p0.x - S(1.5f) * k, p0.y - S(1.5f) * k},
                          {p0.x + side + S(1.5f) * k, p0.y + side + S(1.5f) * k}, C(255, 255, 255, 0.9f));
        dl->AddImage(gamerpics_[i]->ref(), p0, {p0.x + side, p0.y + side}, {0, 0}, {1, 1}, C(255, 255, 255));
      }
      drew = !gamerpics_.empty();
      break;
    }
    case Art::kNone:
      break;
  }
  dl->PopClipRect();
  return drew;
}

// An avatar standing on the floor of [a, b): its shadow, a little light
// where it stands, then the figure, fading in when it first shows.
void App::DrawAvatar(ImDrawList* dl, LiveAvatar& live, ImVec2 a, ImVec2 b, float fade, float zoom) {
  const float in = Ease(float((Now() - live.first_at) / 0.5));
  const float k = (b.y - a.y) / std::max(1.0f, live.size.y);
  const ImVec2 feet = {(a.x + b.x) / 2, a.y + live.ground * k};
  const float w = b.x - a.x;
  const float floor = fade * in * std::clamp((b.y - feet.y) / (S(40)), 0.0f, 1.0f);
  if (floor > 0.01f) {
    dcc::ui::RadialGradient(dl, feet, {w * 0.42f, w * 0.075f}, C(255, 255, 255, 0.55f * floor),
                            C(255, 255, 255, 0.0f));
    dcc::ui::RadialGradient(dl, {feet.x, feet.y + S(2)}, {w * 0.15f, w * 0.026f}, C(20, 26, 34, 0.42f * floor),
                            C(20, 26, 34, 0.0f));
  }
  // Brought closer, the figure runs past the frame: its top and bottom fade
  // out there instead of ending on a straight line.
  const ImVec2 uv = live.texture.part();
  const float cut = std::clamp((zoom - 1.0f) * 3.0f, 0.0f, 1.0f);
  const float top = (b.y - a.y) * 0.05f, bottom = (b.y - a.y) * 0.16f;
  const float rows[4] = {a.y, a.y + top, b.y - bottom, b.y};
  const float alphas[4] = {1.0f - cut, 1.0f, 1.0f, 1.0f - cut};
  dl->PushTexture(live.texture.ref());
  dl->PrimReserve(18, 8);
  const ImDrawIdx base = ImDrawIdx(dl->_VtxCurrentIdx);
  for (int i = 0; i < 4; ++i) {
    const float v = uv.y * (rows[i] - a.y) / (b.y - a.y);
    const ImU32 col = C(255, 255, 255, fade * in * alphas[i]);
    dl->PrimWriteVtx({a.x, rows[i]}, {0, v}, col);
    dl->PrimWriteVtx({b.x, rows[i]}, {uv.x, v}, col);
  }
  for (int i = 0; i < 3; ++i) {
    const ImDrawIdx r = ImDrawIdx(base + i * 2);
    dl->PrimWriteIdx(r);
    dl->PrimWriteIdx(ImDrawIdx(r + 1));
    dl->PrimWriteIdx(ImDrawIdx(r + 3));
    dl->PrimWriteIdx(r);
    dl->PrimWriteIdx(ImDrawIdx(r + 3));
    dl->PrimWriteIdx(ImDrawIdx(r + 2));
  }
  dl->PopTexture();
}

// The player's avatar beside the Play channel's tiles, turned a little
// towards them, as the dashboard stood it on its home. It waves when it
// first comes.
void App::DrawHomeAvatar(ImDrawList* dl, float shift, float fade) {
  if (!home_avatar_.view || fade <= 0.01f || alpha_ <= 0.01f) {
    return;
  }
  const ImVec2 a = P(1020, 88 + shift), b = P(1280, 648 + shift);
  AvatarView::Pose pose;
  pose.time = Now() - opened_at_;
  pose.yaw = -0.38;
  pose.wave = WaveAt(Now() - home_waved_at_);
  if (!Animate(home_avatar_, b.x - a.x, b.y - a.y, pose)) {
    return;
  }
  if (home_waved_at_ < home_avatar_.first_at) {
    home_waved_at_ = home_avatar_.first_at + 0.6;
  }
  DrawAvatar(dl, home_avatar_, a, b, fade, 1.0f);
  const float feet = a.y + home_avatar_.ground * (b.y - a.y) / std::max(1.0f, home_avatar_.size.y);
  const float cx = (a.x + b.x) / 2;
  if (fade > 0.5f) {
    home_rect_ = {cx - S(72), feet - S(430), cx + S(72), feet + S(8)};
  }
}

// The avatars screen: the name on the left as a channel's, with the profile
// it is of all of them, how to turn it and look closer; the avatar in the
// middle, big, on its patch of light.
void App::DrawAvatarScreen(ImDrawList* dl) {
  AvatarScreen& screen = *avatars_;
  const float in = alpha_;
  dl->AddText(fonts_.Get(false), S(28), P(kRowX, 76), C(64, 70, 78, 0.55f), T("Avatars"));
  const std::string& name = screen.names[size_t(screen.index)];
  dl->AddText(fonts_.Get(false), S(46), P(kRowX, 120), C(64, 70, 78), name.c_str());
  float y = 196.0f;
  if (screen.names.size() > 1) {
    char text[64];
    std::snprintf(text, sizeof(text), T("Profile %d of %d"), screen.index + 1, int(screen.names.size()));
    float x = P(kRowX, 0).x;
    Hint(dl, &x, P(0, y).y, 'L', text, true);
    y += 44.0f;
  }
  dl->AddText(fonts_.Get(false), S(18), P(kRowX, y), C(96, 102, 110), T("Turn it: drag it, or the stick, or the arrows."));
  dl->AddText(fonts_.Get(false), S(18), P(kRowX, y + 28), C(96, 102, 110),
              T("Closer: the wheel, the triggers, or up and down."));
  // The items the game gave the profile, lit while they are on.
  if (!screen.awards.empty()) {
    y += 86.0f;
    dl->AddText(fonts_.Get(true), S(19), P(kRowX, y), C(76, 82, 90), T("Awarded by the game"));
    y += 34.0f;
    for (const AwardItem& item : screen.awards) {
      const ImVec2 i0 = P(kRowX, y), i1 = P(kRowX + 48, y + 48);
      dl->AddRectFilled({i0.x - S(3), i0.y - S(3)}, {i1.x + S(3), i1.y + S(3)},
                        screen.trying ? C(156, 206, 52) : C(255, 255, 255, 0.9f), S(4));
      if (item.icon && item.icon->ready()) {
        dl->AddImage(item.icon->ref(), i0, i1, {0, 0}, {1, 1}, C(255, 255, 255));
      }
      dl->AddText(fonts_.Get(false), S(18), P(kRowX + 62, y + 13), C(64, 70, 78), item.name.c_str());
      y += 60.0f;
    }
  }

  const ImVec2 a = P(400, 30), b = P(1180, 704);  // room for what flies round it
  const ImVec2 mid = {(a.x + b.x) / 2, (a.y + b.y) / 2};
  AvatarView::Pose pose;
  pose.time = Now() - screen.opened_at;
  pose.yaw = screen.yaw;
  pose.wave = WaveAt(Now() - screen.waved_at);
  pose.zoom = screen.zoom;
  pose.focus = FocusFor(screen.zoom, screen_avatar_.view ? screen_avatar_.view->height() : 0.0);
  if (Animate(screen_avatar_, b.x - a.x, b.y - a.y, pose)) {
    DrawAvatar(dl, screen_avatar_, a, b, in, screen.zoom);
  } else if (screen_avatar_.view && screen_avatar_.view->status() == AvatarView::Status::kFailed) {
    const char* text = T("This avatar can't be drawn: its parts aren't all in the avatar parts.");
    const ImVec2 ts = fonts_.Measure(false, S(19), text);
    dl->AddText(fonts_.Get(false), S(19), {mid.x - ts.x / 2, mid.y}, C(150, 60, 60), text);
  } else {
    // Still being put together: a ring going round.
    const float t = float(Now()) * 5.0f;
    dl->PathArcTo(mid, S(22), t, t + 4.4f, 32);
    dl->PathStroke(C(120, 176, 40), 0, S(4));
    const char* text = T("Putting the avatar together...");
    const ImVec2 ts = fonts_.Measure(false, S(18), text);
    dl->AddText(fonts_.Get(false), S(18), {mid.x - ts.x / 2, mid.y + S(40)}, C(96, 102, 110), text);
  }

  float x = P(kRowX, 0).x;
  const float ly = P(0, 668).y;
  Hint(dl, &x, ly, 'A', T("Wave"), true);
  Hint(dl, &x, ly, 'B', T("Back"), true);
  if (!screen.awards.empty()) {
    Hint(dl, &x, ly, 'Y', screen.trying ? T("Take off") : T("Try on"), true);
  }
  if (screen.names.size() > 1) {
    Hint(dl, &x, ly, 'L', T("Profile"), true);
  }
}

// LB and RB, as the controller's bumpers: dark pills with their names.
namespace {

void Bumper(ImDrawList* dl, const dcc::ui::Fonts& fonts, ImVec2 a, ImVec2 b, const char* text, float alpha) {
  const float h = b.y - a.y;
  dl->AddRectFilled({a.x, a.y + h * 0.1f}, {b.x, b.y + h * 0.12f}, dcc::ui::Rgba(0, 0, 0, 0.25f * alpha), h * 0.42f);
  dcc::ui::GradientRect(dl, a, b, dcc::ui::Rgba(92, 96, 104, alpha), dcc::ui::Rgba(16, 17, 20, alpha), h * 0.4f);
  dcc::ui::GradientRect(dl, {a.x + h * 0.12f, a.y + h * 0.1f}, {b.x - h * 0.12f, a.y + h * 0.48f},
                        dcc::ui::Rgba(255, 255, 255, 0.32f * alpha), dcc::ui::Rgba(255, 255, 255, 0.04f * alpha),
                        h * 0.3f);
  const float size = h * 0.62f;
  const ImVec2 ts = fonts.Measure(true, size, text);
  dl->AddText(fonts.Get(true), size, {std::round((a.x + b.x - ts.x) / 2), std::round((a.y + b.y - ts.y) / 2)},
              dcc::ui::Rgba(240, 242, 246, alpha), text);
}

}  // namespace

void App::Hint(ImDrawList* dl, float* x, float y, char button, const char* text, bool on_light) {
  const float x0 = *x;
  const float r = S(12);
  if (button == 'L') {
    // LB and RB together.
    const float w = r * 2.6f, h = r * 1.7f;
    Bumper(dl, fonts_, {*x, y - h / 2}, {*x + w, y + h / 2}, "LB", alpha_);
    Bumper(dl, fonts_, {*x + w + S(4), y - h / 2}, {*x + w * 2 + S(4), y + h / 2}, "RB", alpha_);
    *x += w * 2 + S(4) + S(8);
  } else {
    dcc::ui::ControllerButton(dl, fonts_, {*x + r, y}, r, button, alpha_);
    *x += r * 2.3f + S(7);
  }
  const ImVec2 ts = fonts_.Measure(true, S(19), text);
  if (on_light) {
    dl->AddText(fonts_.Get(true), S(19), {*x, y - ts.y / 2}, C(64, 70, 78), text);
  } else {
    dl->AddText(fonts_.Get(true), S(19), {*x + S(1), y - ts.y / 2 + S(1)}, C(0, 0, 0, 0.6f), text);
    dl->AddText(fonts_.Get(true), S(19), {*x, y - ts.y / 2}, C(236, 240, 246), text);
  }
  hint_rects_.push_back({button, ImVec4(x0, y - S(16), *x + ts.x, y + S(16))});
  *x += ts.x + S(20);
}

void App::DrawLegend(ImDrawList* dl) {
  float x = P(kRowX, 0).x;
  const float y = P(0, 668).y;
  Hint(dl, &x, y, 'A', T("Select"), true);
  Hint(dl, &x, y, 'B', T("Back"), true);
}

// "4:05 · about 6 min left" while a command works (the guess counting down
// between nacho_setup.py's), "Took 12:30" when it's done.
std::string App::DialogClock(const Dialog& d) const {
  if (d.command.empty() || d.command == "inspect" || d.command == "play" || d.command == "report" ||
      d.command == "compiler" || d.command == "reset-settings") {
    return {};  // quick, or not a command (the log, the game that closed)
  }
  const std::string spent = Clock((d.done ? d.ended_at : Now()) - d.started_at);
  char text[96];
  if (d.done) {
    std::snprintf(text, sizeof(text), T("Took %s"), spent.c_str());
    return text;
  }
  if (d.left < 0.0) {
    return spent;
  }
  const double left = std::max(0.0, d.left - (Now() - d.left_at));
  if (left < 60.0) {
    std::snprintf(text, sizeof(text), "%s", T("less than a minute left"));
  } else if (left < 90.0) {
    std::snprintf(text, sizeof(text), "%s", T("about a minute left"));
  } else if (left < 3600.0) {
    std::snprintf(text, sizeof(text), T("about %d min left"), int(left / 60.0 + 0.5));
  } else {
    const int minutes = int(left / 60.0 + 0.5);
    std::snprintf(text, sizeof(text), T("about %d h %02d min left"), minutes / 60, minutes % 60);
  }
  return spent + "  \xc2\xb7  " + text;
}

// A command at work, in a blade of the guide over the dashboard: its step, a
// bar of lime glass for how far it is, and the last of what it said. When it
// ends, what it found or why it failed.
void App::DrawDialog(ImDrawList* dl, ImVec2 size) {
  Dialog& d = *dialog_;
  dl->AddRectFilled({0, 0}, size, C(10, 14, 20, 0.5f));
  const ImVec2 c = {size.x / 2, size.y / 2};
  const ImVec2 a = {c.x - S(330), c.y - S(170)};
  const ImVec2 b = {c.x + S(330), c.y + S(170)};
  dcc::ui::DrawBladePanel(dl, Pen(), a, b, S(12));
  const float x = a.x + S(30), w = b.x - S(24) - x;
  float y = a.y + S(18);
  dl->AddText(fonts_.Get(true), S(24), {x, y}, C(240, 244, 248),
              fonts_.Fit(true, S(24), d.title, w).c_str());
  y += S(36);
  const char* state = !d.done ? nullptr : d.ok ? T("Done.") : T("It didn't work.");
  const std::string step = state ? std::string(state) : d.step;
  // On its right, the time it has taken and the time left.
  const std::string clock = DialogClock(d);
  float step_w = w;
  if (!clock.empty()) {
    const float cw = fonts_.Measure(false, S(17), clock.c_str()).x;
    dl->AddText(fonts_.Get(false), S(17), {x + w - cw, y + S(2)}, C(170, 180, 192), clock.c_str());
    step_w = w - cw - S(18);
  }
  dl->AddText(fonts_.Get(false), S(19), {x, y}, d.done && !d.ok ? C(255, 150, 140) : C(214, 220, 228),
              fonts_.Fit(false, S(19), step, step_w).c_str());
  y += S(30);
  if (d.progress >= 0.0f || !d.done) {
    // The track, then the glass up to how far it is (a sweep while it can't tell).
    const ImVec2 t0 = {x, y}, t1 = {x + w, y + S(16)};
    dl->AddRectFilled({t0.x - S(1), t0.y - S(1)}, {t1.x + S(1), t1.y + S(1)}, C(16, 20, 26, 0.9f));
    dcc::ui::GradientRect(dl, t0, t1, C(36, 42, 50), C(48, 56, 66), 0);
    if (d.progress >= 0.0f) {
      if (d.progress > 0.0f) {
        dcc::ui::FocusBar(dl, Pen(), t0, {t0.x + w * std::min(1.0f, d.progress), t1.y});
      }
    } else {
      const float sweep = float(std::fmod(Now() * 0.6, 1.0));
      const float s0 = t0.x + (w + S(120)) * sweep - S(120);
      dl->PushClipRect(t0, t1, true);
      dcc::ui::FocusBar(dl, Pen(), {s0, t0.y}, {s0 + S(120), t1.y});
      dl->PopClipRect();
    }
    y += S(30);
  }
  if (!d.error.empty()) {
    dl->AddText(fonts_.Get(true), S(18), {x, y}, C(255, 160, 150), d.error.c_str(), nullptr, w);
    y += fonts_.Get(true)->CalcTextSizeA(S(18), FLT_MAX, w, d.error.c_str()).y + S(8);
  }
  // What it found, when it looked for packages.
  std::vector<std::string> lines;
  const Json& items = d.result["items"];
  if (d.done && items.type() == Json::Type::kArray) {
    static const std::map<std::string_view, const char*> kKinds = {
        {"game", "The game"}, {"title_update", "Title update"}, {"dlc", "City Lights DLC"},
        {"profile", "A profile"}, {"system_update", "The console's system update"},
        {"avatar_parts", "The avatar parts"}, {"xex", "The game's XEX"}};
    if (items.size() == 0) {
      lines.push_back(T("Nothing found here."));
    }
    for (const Json& item : items.items()) {
      const auto kind = kKinds.find(item["kind"].text());
      const std::string name = kind != kKinds.end() ? T(kind->second) : item["kind"].text();
      lines.push_back(name + ": " + Utf8(PathFromUtf8(item["path"].text()).filename()));
    }
  } else if (d.done && d.result["lines"].type() == Json::Type::kArray) {
    for (const Json& line : d.result["lines"].items()) {  // what prepare did
      lines.push_back(line.text());
    }
  } else {
    lines = d.lines;
  }
  // The gamertag box takes the bottom of the blade.
  const float box_h = d.done && d.asks_gamertag ? S(84) : 0.0f;
  if (box_h > 0.0f) {
    const float by = b.y - S(48) - box_h;
    dl->AddText(fonts_.Get(true), S(18), {x, by}, C(230, 236, 244), T("Profile's gamertag"));
    const ImVec2 f0 = {x, by + S(26)}, f1 = {x + S(300), by + S(60)};
    dl->AddRectFilled(f0, f1, C(244, 246, 250), S(4));
    dl->AddRect(f0, f1, C(156, 206, 52), S(4), 0, S(2));
    const float ty = f0.y + (f1.y - f0.y - S(20)) / 2;
    dl->AddText(fonts_.Get(false), S(20), {f0.x + S(10), ty}, C(30, 34, 40), d.gamertag.c_str());
    const float caret = f0.x + S(10) + fonts_.Measure(false, S(20), d.gamertag.c_str()).x + S(1);
    if (std::fmod(Now(), 1.0) < 0.55) {
      dl->AddRectFilled({caret, ty + S(1)}, {caret + S(2), ty + S(21)}, C(30, 34, 40));
    }
    dl->AddText(fonts_.Get(false), S(15), {f1.x + S(14), ty}, C(170, 180, 192),
                T("Type it to import the profile, or leave it empty to skip it."), nullptr,
                b.x - S(24) - f1.x - S(14));
  }
  const float line_h = S(21);
  const int room = std::max(1, int((b.y - S(52) - box_h - y) / line_h));
  const size_t first = lines.size() > size_t(room) ? lines.size() - size_t(room) : 0;
  dl->PushClipRect({x, y}, {x + w, b.y - S(48) - box_h}, true);
  for (size_t i = first; i < lines.size(); ++i) {
    dl->AddText(fonts_.Get(false), S(16), {x, y}, C(186, 196, 208),
                fonts_.Fit(false, S(16), lines[i], w).c_str());
    y += line_h;
  }
  dl->PopClipRect();
  float hx = x;
  const float hy = b.y - S(24);
  if (d.done && d.ok && d.next != Do::kNothing) {
    const char* next = d.next == Do::kPrepare        ? T("Prepare")
                       : d.next == Do::kBuild        ? T("Build now")
                       : d.next == Do::kRunInstaller ? T("Install")
                                                     : T("Play");
    Hint(dl, &hx, hy, 'A', next, false);
    Hint(dl, &hx, hy, 'B', T("Close"), false);
  } else if (d.done) {
    Hint(dl, &hx, hy, 'A', T("Close"), false);
    if (CanReport(d)) {
      Hint(dl, &hx, hy, 'Y', T("Report problem"), false);
    }
  } else {
    Hint(dl, &hx, hy, 'B', T("Cancel"), false);
  }
}

}  // namespace nacho

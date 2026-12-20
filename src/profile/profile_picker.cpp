// nacho-recomp: the profile picker (see profile_picker.h).

#include "profile_picker.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgui.h>

#include <rex/hid/input_system.h>
#include <rex/hid/pad.h>
#include <rex/logging/log_category.h>
#include <rex/ui/ui_system.h>

#include "../avatar/avatar_profile.h"
#include "../ui/keyboard.h"
#include "../ui/ui_common.h"
#include "gamer_picture.h"

namespace dcc {
namespace {

using ui::kBackBottom;
using ui::kBackTop;
using ui::kText;
using ui::kTextDim;
using ui::kTextOnFocus;
using ui::kTile;
using ui::kTileFocus;

bool portuguese = false;

const char* T(const char* en) {
  if (!portuguese) {
    return en;
  }
  static const std::unordered_map<std::string_view, const char*> kPt = {
      {"Who's playing?", "Quem vai jogar?"},
      {"New profile", "Novo perfil"},
      {"Play", "Jogar"},
      {"Delete", "Apagar"},
      {"Create", "Criar"},
      {"Cancel", "Cancelar"},
      {"Yes", "Sim"},
      {"No", "Não"},
      {"OK", "OK"},
      {"Gamertag of the new profile:", "Gamertag do novo perfil:"},
      {"Delete the profile %s? Its avatar and outfits go with it; its saves and achievements stay.",
       "Apagar o perfil %s? O avatar e os visuais dele vão junto; os saves e as conquistas ficam."},
      {"Your avatar in avatar/manifest.bin goes to the first profile you make.",
       "O seu avatar em avatar/manifest.bin vai para o primeiro perfil que você criar."},
      {"Mouse: click a profile to play. Keyboard: arrows, Enter, N new, Delete.",
       "Mouse: clique num perfil para jogar. Teclado: setas, Enter, N novo, Delete apaga."},
      {"A gamertag has 1 to 15 characters.", "Uma gamertag tem de 1 a 15 caracteres."},
      {"A gamertag starts with a letter.", "Uma gamertag começa com uma letra."},
      {"A gamertag has only letters, digits and spaces.",
       "Uma gamertag só tem letras, números e espaços."},
      {"A gamertag can't end with a space or have two in a row.",
       "Uma gamertag não pode terminar com espaço nem ter dois seguidos."},
      {"There is a profile with that gamertag already.", "Já existe um perfil com essa gamertag."},
      {"Could not delete the profile.", "Não foi possível apagar o perfil."},
  };
  auto found = kPt.find(en);
  return found == kPt.end() ? en : found->second;
}

constexpr int16_t kStickDeadZone = 16000;

struct PickerState {
  bool done = false;
  std::optional<Profile> chosen;
};

class ProfilePickerDialog final : public rex::ui::DialogBase {
 public:
  ProfilePickerDialog(rex::hid::IInputSystem& input, const ui::Fonts& fonts,
                      std::shared_ptr<PickerState> state)
      : input_(input), fonts_(fonts), state_(std::move(state)) {
    Reload(LastProfile());
    std::error_code ec;
    legacy_avatar_ = std::filesystem::exists(AvatarDir() / "manifest.bin", ec);
  }

  bool NeedsContinuousPaint() const override { return true; }
  // No game runs yet, so there is nothing to hold back; and exclusive input
  // would blank the controller for this screen too.
  bool WantsExclusiveInput() const override { return false; }

  bool Draw(ImGuiIO& io) override {
    // Textures let go of last frame, now that it has been drawn (a texture
    // must outlive the frame whose draw lists use it).
    retired_pictures_.clear();
    if (state_->done) {
      pictures_.clear();
      gamer_pictures_.clear();
      return false;
    }
    size_ = io.DisplaySize;
    scale_ = std::clamp(size_.y / 900.0f, 0.6f, 2.5f);
    if (!modal_) {
      PollPad();
      PollKeys();
    } else {
      PollModal();
    }
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(size_);
    ImGui::SetNextWindowFocus();
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##nacho_profile_picker", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilledMultiColor({0, 0}, size_, kBackTop, kBackTop, kBackBottom, kBackBottom);
    ui::RadialGradient(dl, {size_.x / 2, size_.y * 0.5f}, {size_.x * 0.5f, size_.y * 0.5f},
                       IM_COL32(110, 170, 255, 40), IM_COL32(110, 170, 255, 0));
    if (!modal_) {
      Mouse(io);
    }
    DrawCards(dl);
    DrawLegend(dl);
    if (modal_) {
      DrawModal(dl);
    }
    ImGui::End();
    ImGui::PopStyleVar(2);
    // Closes on the next frame, which no longer draws the pictures.
    return true;
  }

 private:
  float S(float v) const { return v * scale_; }
  int Count() const { return int(profiles_.size()) + 1; }  // + "New profile"
  bool IsNew(int index) const { return index == int(profiles_.size()); }

  void Reload(const std::string& focus_gamertag) {
    profiles_ = ListProfiles();
    focus_ = int(profiles_.size());  // "New profile" when there are none
    for (size_t i = 0; i < profiles_.size(); ++i) {
      if (profiles_[i].gamertag == focus_gamertag) {
        focus_ = int(i);
      }
    }
    if (!profiles_.empty() && focus_ == int(profiles_.size()) && focus_gamertag.empty()) {
      focus_ = 0;
    }
    for (auto& [name, texture] : pictures_) {
      retired_pictures_.push_back(std::move(texture));
    }
    pictures_.clear();
    for (auto& [name, texture] : gamer_pictures_) {
      retired_pictures_.push_back(std::move(texture));
    }
    gamer_pictures_.clear();
  }

  void Choose(int index) {
    if (IsNew(index)) {
      AskNewProfile();
      return;
    }
    SetActiveProfile(profiles_[index]);
    state_->chosen = profiles_[index];
    state_->done = true;
  }

  // --- Messages -----------------------------------------------------------------

  struct Modal {
    std::string text;
    std::string error;
    std::vector<std::string> buttons;
    int focus = 0;
    int cancel = -1;
    bool text_input = false;
    std::array<char, 32> value = {};
    bool first_frame = true;
    std::function<bool(int, const std::string&)> done;  // false keeps it open
  };

  void AskNewProfile() {
    Modal modal;
    modal.text = T("Gamertag of the new profile:");
    modal.buttons = {T("Create"), T("Cancel")};
    modal.cancel = 1;
    modal.text_input = true;
    // "Player N", the first one free.
    for (int n = int(profiles_.size()) + 1; n < 100; ++n) {
      const std::string name = "Player " + std::to_string(n);
      if (ValidGamertag(name, nullptr)) {
        std::snprintf(modal.value.data(), modal.value.size(), "%s", name.c_str());
        break;
      }
    }
    modal.done = [this](int answer, const std::string& value) {
      if (answer != 0) {
        return true;
      }
      std::string error;
      std::array<uint8_t, 1000> legacy{};
      const uint8_t* manifest = nullptr;
      // The avatar of avatar/manifest.bin goes to the first profile.
      if (profiles_.empty() && legacy_avatar_) {
        std::ifstream in(AvatarDir() / "manifest.bin", std::ios::binary);
        if (in.read(reinterpret_cast<char*>(legacy.data()), legacy.size())) {
          manifest = legacy.data();
        }
      }
      auto created = CreateProfile(value, manifest, &error);
      if (!created) {
        modal_->error = T(error.c_str());
        return false;
      }
      Reload(created->gamertag);
      return true;
    };
    modal_ = std::move(modal);
  }

  void AskDelete(int index) {
    if (IsNew(index)) {
      return;
    }
    const Profile profile = profiles_[index];
    char text[512];
    std::snprintf(text, sizeof(text),
                  T("Delete the profile %s? Its avatar and outfits go with it; its saves and "
                    "achievements stay."),
                  profile.gamertag.c_str());
    Modal modal;
    modal.text = text;
    modal.buttons = {T("Yes"), T("No")};
    modal.focus = 1;
    modal.cancel = 1;
    modal.done = [this, profile](int answer, const std::string&) {
      if (answer == 0) {
        std::string error;
        if (!DeleteProfile(profile, &error)) {
          modal_->error = std::string(T("Could not delete the profile.")) + " " + error;
          modal_->buttons = {T("OK")};
          modal_->focus = 0;
          modal_->cancel = 0;
          modal_->done = [](int, const std::string&) { return true; };
          return false;
        }
        Reload({});
      }
      return true;
    };
    modal_ = std::move(modal);
  }

  void Answer(int answer) {
    // A copy: the answer may replace the modal.
    auto done = modal_->done;
    const std::string value(modal_->value.data());
    pad_buttons_ = 0xFFFF;
    if (!done || done(answer, value)) {
      modal_.reset();
    }
  }

  // --- Input --------------------------------------------------------------------------

  uint16_t PadButtons() {
    // Before the game runs nothing else holds the input system, so reading
    // it from the UI thread is safe here.
    // A key that is also the pad's button (the keyboard as a controller) is
    // taken as a key, in PollKeys: a name typed with Space isn't the pad's A.
    if (dcc::keyboard::InUse()) {
      return 0;
    }
    auto reading = input_.GetState(0);
    if (!reading) {
      return 0;
    }
    uint16_t buttons = reading->state.buttons;
    if (reading->state.thumb_lx < -kStickDeadZone) buttons |= rex::hid::kPadDPadLeft;
    if (reading->state.thumb_lx > kStickDeadZone) buttons |= rex::hid::kPadDPadRight;
    return buttons;
  }

  void Move(int dir) {
    focus_ = std::clamp(focus_ + dir, 0, Count() - 1);
  }

  void PollPad() {
    const uint16_t buttons = PadButtons();
    if (pad_buttons_ == 0xFFFF) {
      pad_buttons_ = buttons;
      return;
    }
    const uint16_t pressed = buttons & ~pad_buttons_;
    pad_buttons_ = buttons;
    if (pressed & rex::hid::kPadDPadLeft) Move(-1);
    if (pressed & rex::hid::kPadDPadRight) Move(1);
    if (pressed & rex::hid::kPadY) AskNewProfile();
    if (pressed & rex::hid::kPadX) AskDelete(focus_);
    if (pressed & (rex::hid::kPadA | rex::hid::kPadStart)) Choose(focus_);
  }

  void PollKeys() {
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) Move(-1);
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow)) Move(1);
    if (ImGui::IsKeyPressed(ImGuiKey_N, false)) AskNewProfile();
    if (ImGui::IsKeyPressed(ImGuiKey_Delete, false)) AskDelete(focus_);
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false) ||
        ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
      Choose(focus_);
    }
  }

  void PollModal() {
    Modal& modal = *modal_;
    const uint16_t buttons = PadButtons();
    if (pad_buttons_ == 0xFFFF) {
      pad_buttons_ = buttons;
      return;
    }
    const uint16_t pressed = buttons & ~pad_buttons_;
    pad_buttons_ = buttons;
    const int count = int(modal.buttons.size());
    if ((pressed & rex::hid::kPadDPadLeft) && modal.focus > 0) --modal.focus;
    if ((pressed & rex::hid::kPadDPadRight) && modal.focus + 1 < count) ++modal.focus;
    if (!ImGui::GetIO().WantTextInput) {
      if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) && modal.focus > 0) --modal.focus;
      if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) && modal.focus + 1 < count) ++modal.focus;
    }
    if (pressed & rex::hid::kPadA) {
      Answer(modal.focus);
    } else if ((pressed & rex::hid::kPadB) && modal.cancel >= 0) {
      Answer(modal.cancel);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
               ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)) {
      Answer(modal.text_input ? 0 : modal.focus);
    } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && modal.cancel >= 0) {
      Answer(modal.cancel);
    }
  }

  // --- Layout -------------------------------------------------------------------------

  ImVec2 CardSize() const { return {S(210), S(300)}; }
  float CardGap() const { return S(24); }
  ImVec4 CardRect(int index) const {
    const ImVec2 card = CardSize();
    const float total = Count() * card.x + (Count() - 1) * CardGap();
    float left = (size_.x - total) / 2;
    if (total > size_.x - S(80)) {
      // Too many to fit: keep the focused one on screen.
      const float focus_x = focus_ * (card.x + CardGap());
      left = std::clamp(size_.x / 2 - card.x / 2 - focus_x, size_.x - S(40) - total, S(40));
    }
    return {left + index * (card.x + CardGap()), size_.y * 0.5f - card.y / 2, card.x, card.y};
  }
  static bool Contains(const ImVec4& r, const ImVec2& p) {
    return p.x >= r.x && p.y >= r.y && p.x < r.x + r.z && p.y < r.y + r.w;
  }

  void Mouse(ImGuiIO& io) {
    const bool moved = io.MouseDelta.x != 0 || io.MouseDelta.y != 0;
    for (int i = 0; i < Count(); ++i) {
      if (!Contains(CardRect(i), io.MousePos)) {
        continue;
      }
      ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      if (moved) {
        focus_ = i;
      }
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        focus_ = i;
        Choose(i);
        return;
      }
      if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) {
        AskDelete(i);
        return;
      }
    }
    for (size_t i = 0; i < legend_rects_.size(); ++i) {
      if (Contains(legend_rects_[i], io.MousePos)) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
          if (i == 0) Choose(focus_);
          if (i == 1) AskNewProfile();
          if (i == 2) AskDelete(focus_);
          return;
        }
      }
    }
  }

  // --- Drawing ----------------------------------------------------------------------------

  ui::Texture* Picture(const Profile& profile) {
    auto found = pictures_.find(profile.gamertag);
    if (found != pictures_.end()) {
      return found->second.get();
    }
    std::unique_ptr<ui::Texture> texture;
    ProfilePicture picture;
    if (LoadPicture(profile.dir, &picture)) {
      texture = std::make_unique<ui::Texture>();
      texture->Set(picture.width, picture.height, picture.rgba.data());
    }
    return pictures_.emplace(profile.gamertag, std::move(texture)).first->second.get();
  }

  // The profile's gamer picture, when it shows one rather than its avatar.
  ui::Texture* GamerPicture(const Profile& profile) {
    auto found = gamer_pictures_.find(profile.gamertag);
    if (found != gamer_pictures_.end()) {
      return found->second.get();
    }
    std::unique_ptr<ui::Texture> texture;
    gamerpic::Picture picture;
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;
    if (gamerpic::LoadChosen(profile.dir, &picture) &&
        ui::DecodePng(picture.png.data(), picture.png.size(), &w, &h, &rgba)) {
      texture = std::make_unique<ui::Texture>();
      texture->Set(w, h, rgba.data());
    }
    return gamer_pictures_.emplace(profile.gamertag, std::move(texture)).first->second.get();
  }

  void DrawCards(ImDrawList* dl) {
    const std::string title = T("Who's playing?");
    const ImVec2 t = fonts_.Measure(true, S(34), title.c_str());
    dl->AddText(fonts_.Get(true), S(34), {(size_.x - t.x) / 2, size_.y * 0.5f - S(230)}, kText,
                title.c_str());
    for (int i = 0; i < Count(); ++i) {
      const ImVec4 r = CardRect(i);
      const bool focus = i == focus_;
      const ImVec2 a = {r.x, r.y}, b = {r.x + r.z, r.y + r.w};
      dl->AddRectFilled(a, b, focus ? kTileFocus : kTile, S(10));
      const ImU32 text = focus ? kTextOnFocus : kText;
      const float pad = S(12);
      const ImVec4 picture = {r.x + pad, r.y + pad, r.z - 2 * pad, r.w - S(78)};
      if (IsNew(i)) {
        // A big plus.
        const ImVec2 c = {picture.x + picture.z / 2, picture.y + picture.w / 2};
        const float arm = S(34), thick = S(8);
        dl->AddRectFilled({c.x - arm, c.y - thick / 2}, {c.x + arm, c.y + thick / 2}, text, S(3));
        dl->AddRectFilled({c.x - thick / 2, c.y - arm}, {c.x + thick / 2, c.y + arm}, text, S(3));
        const std::string label = T("New profile");
        const ImVec2 l = fonts_.Measure(true, S(19), label.c_str());
        dl->AddText(fonts_.Get(true), S(19), {r.x + (r.z - l.x) / 2, r.y + r.w - S(56)}, text,
                    label.c_str());
        continue;
      }
      const Profile& profile = profiles_[i];
      ui::Texture* texture = Picture(profile);
      if (ui::Texture* gamer = GamerPicture(profile); gamer && gamer->ready()) {
        // A gamer picture: square, framed, in the middle of the card.
        const float side = std::min(picture.z, picture.w) * 0.82f;
        const ImVec2 p = {picture.x + (picture.z - side) / 2, picture.y + (picture.w - side) / 2};
        dl->AddRectFilled({p.x - S(3), p.y - S(3)}, {p.x + side + S(3), p.y + side + S(3)},
                          focus ? IM_COL32(10, 20, 36, 120) : IM_COL32(0, 0, 0, 110), S(4));
        dl->AddImageRounded(gamer->ref(), p, {p.x + side, p.y + side}, {0, 0}, {1, 1},
                            IM_COL32(255, 255, 255, 255), S(3));
      } else if (texture && texture->ready()) {
        // Fit the picture in its box, keeping its shape.
        const float k = std::min(picture.z / texture->width(), picture.w / texture->height());
        const float w = texture->width() * k, h = texture->height() * k;
        const ImVec2 p = {picture.x + (picture.z - w) / 2, picture.y + (picture.w - h) / 2};
        dl->AddImage(texture->ref(), p, {p.x + w, p.y + h});
      } else {
        // No picture yet (the game draws one once it runs): a silhouette.
        const ImVec2 c = {picture.x + picture.z / 2, picture.y + picture.w * 0.4f};
        const ImU32 shade = focus ? IM_COL32(10, 20, 36, 90) : IM_COL32(255, 255, 255, 40);
        dl->AddCircleFilled(c, S(30), shade);
        dl->AddEllipseFilled({c.x, c.y + S(90)}, {S(52), S(46)}, shade);
      }
      const std::string name = fonts_.Fit(true, S(19), profile.gamertag, r.z - 2 * pad);
      const ImVec2 n = fonts_.Measure(true, S(19), name.c_str());
      dl->AddText(fonts_.Get(true), S(19), {r.x + (r.z - n.x) / 2, r.y + r.w - S(60)}, text,
                  name.c_str());
      const std::string xuid = FormatXuid(profile.xuid);
      const ImVec2 x = fonts_.Measure(false, S(12), xuid.c_str());
      dl->AddText(fonts_.Get(false), S(12), {r.x + (r.z - x.x) / 2, r.y + r.w - S(32)},
                  focus ? IM_COL32(10, 20, 36, 170) : kTextDim, xuid.c_str());
    }
    if (profiles_.empty() && legacy_avatar_) {
      const std::string hint = T("Your avatar in avatar/manifest.bin goes to the first profile you make.");
      const ImVec2 h = fonts_.Measure(false, S(15), hint.c_str());
      dl->AddText(fonts_.Get(false), S(15), {(size_.x - h.x) / 2, size_.y * 0.5f + S(180)},
                  kTextDim, hint.c_str());
    }
  }

  void DrawLegend(ImDrawList* dl) {
    const float h = S(46);
    const float y = size_.y - h;
    dl->AddRectFilled({0, y}, {size_.x, size_.y}, IM_COL32(0, 0, 0, 90));
    legend_rects_.clear();
    float x = S(24);
    struct Item {
      const char* key;
      ImU32 colour;
      const char* text;
    };
    const Item items[] = {
        {"A", IM_COL32(96, 176, 64, 255), T("Play")},
        {"Y", IM_COL32(214, 170, 40, 255), T("New profile")},
        {"X", IM_COL32(52, 110, 200, 255), T("Delete")},
    };
    for (const Item& item : items) {
      const float w = ui::DrawButtonHint(dl, fonts_, x, y + h / 2, scale_, item.key, item.colour,
                                         item.text);
      legend_rects_.push_back({x, y, w, h});
      x += w + S(28);
    }
    const std::string hint =
        T("Mouse: click a profile to play. Keyboard: arrows, Enter, N new, Delete.");
    const ImVec2 t = fonts_.Measure(false, S(12), hint.c_str());
    if (x + t.x + S(24) < size_.x) {
      dl->AddText(fonts_.Get(false), S(12), {size_.x - t.x - S(24), y + (h - t.y) / 2}, kTextDim,
                  hint.c_str());
    }
  }

  void DrawModal(ImDrawList* dl) {
    Modal& modal = *modal_;
    dl->AddRectFilled({0, 0}, size_, IM_COL32(0, 0, 0, 140));
    const float w = std::min(size_.x - S(40), S(520));
    const float pad = S(20);
    const float text_size = S(17);
    const ImVec2 text =
        fonts_.Get(false)->CalcTextSizeA(text_size, FLT_MAX, w - 2 * pad, modal.text.c_str());
    const ImVec2 error = modal.error.empty()
                             ? ImVec2(0, 0)
                             : fonts_.Get(false)->CalcTextSizeA(S(15), FLT_MAX, w - 2 * pad,
                                                                modal.error.c_str());
    const float button_h = S(40);
    const float input_h = modal.text_input ? S(44) : 0;
    const float h = pad + text.y + pad + input_h + (error.y > 0 ? error.y + S(10) : 0) +
                    button_h + pad;
    const ImVec2 a = {(size_.x - w) / 2, (size_.y - h) / 2};
    dl->AddRectFilled(a, {a.x + w, a.y + h}, IM_COL32(30, 44, 68, 255), S(8));
    dl->AddRect(a, {a.x + w, a.y + h}, IM_COL32(120, 190, 255, 120), S(8));
    dl->AddText(fonts_.Get(false), text_size, {a.x + pad, a.y + pad}, kText, modal.text.c_str(),
                nullptr, w - 2 * pad);
    float y = a.y + pad + text.y + pad;
    if (modal.text_input) {
      ImGui::SetCursorScreenPos({a.x + pad, y});
      ImGui::PushItemWidth(w - 2 * pad);
      ImGui::PushFont(fonts_.Get(false), S(18));
      if (modal.first_frame) {
        ImGui::SetKeyboardFocusHere();
      }
      ImGui::InputText("##gamertag", modal.value.data(), 16);
      ImGui::PopFont();
      ImGui::PopItemWidth();
      y += input_h;
    }
    modal.first_frame = false;
    if (error.y > 0) {
      dl->AddText(fonts_.Get(false), S(15), {a.x + pad, y}, IM_COL32(255, 140, 130, 255),
                  modal.error.c_str(), nullptr, w - 2 * pad);
      y += error.y + S(10);
    }
    const int count = int(modal.buttons.size());
    float x = a.x + w - pad;
    std::vector<ImVec4> rects(count);
    for (int i = count - 1; i >= 0; --i) {
      const ImVec2 t = fonts_.Measure(true, S(16), modal.buttons[i].c_str());
      const float bw = std::max(S(90), t.x + S(28));
      x -= bw;
      rects[i] = {x, y, bw, button_h};
      x -= S(10);
    }
    const ImGuiIO& io = ImGui::GetIO();
    int clicked = -1;
    for (int i = 0; i < count; ++i) {
      const ImVec4& r = rects[i];
      if (Contains(r, io.MousePos) && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) {
        modal.focus = i;
      }
      if (Contains(r, io.MousePos) && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
        clicked = i;
      }
      const bool focus = i == modal.focus;
      dl->AddRectFilled({r.x, r.y}, {r.x + r.z, r.y + r.w}, focus ? kTileFocus : kTile, S(6));
      const ImVec2 t = fonts_.Measure(true, S(16), modal.buttons[i].c_str());
      dl->AddText(fonts_.Get(true), S(16), {r.x + (r.z - t.x) / 2, r.y + (r.w - t.y) / 2},
                  focus ? kTextOnFocus : kText, modal.buttons[i].c_str());
    }
    if (clicked >= 0) {
      Answer(clicked);
    }
  }

  rex::hid::IInputSystem& input_;
  const ui::Fonts& fonts_;
  std::shared_ptr<PickerState> state_;
  std::vector<Profile> profiles_;
  std::map<std::string, std::unique_ptr<ui::Texture>> pictures_;
  std::map<std::string, std::unique_ptr<ui::Texture>> gamer_pictures_;
  std::vector<std::unique_ptr<ui::Texture>> retired_pictures_;
  std::optional<Modal> modal_;
  std::vector<ImVec4> legend_rects_;
  bool legacy_avatar_ = false;
  int focus_ = 0;
  uint16_t pad_buttons_ = 0xFFFF;
  ImVec2 size_ = {1280, 720};
  float scale_ = 1.0f;
};

}  // namespace

std::optional<Profile> PickProfile(rex::ui::IUISystem& ui, rex::hid::IInputSystem& input,
                                   uint32_t user_language,
                                   const std::function<bool()>& run_frame) {
  if (const char* wanted = std::getenv("DCC_PROFILE"); wanted && *wanted) {
    for (const Profile& profile : ListProfiles()) {
      if (profile.gamertag == wanted) {
        SetActiveProfile(profile);
        return profile;
      }
    }
    REXLOG_WARN("Profiles: DCC_PROFILE '{}' doesn't name a profile", wanted);
  }
  portuguese = ui::UsePortuguese(user_language);
  auto state = std::make_shared<PickerState>();
  ui.AddDialog(std::make_unique<ProfilePickerDialog>(input, ui::LoadFonts(ui.GetFonts()), state));
  while (!state->done && run_frame()) {
  }
  // One more frame so the picker's Draw returns false and goes away.
  if (state->done) {
    run_frame();
  }
  return state->chosen;
}

}  // namespace dcc

// nacho-recomp: the keyboard as player 1's controller (see keyboard.h).

#include "keyboard.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <string>
#include <utility>

#include <imgui.h>

#include <rex/logging/log_category.h>
#include <rex/path_settings.h>
#include <rex/setting.h>
#include <rex/settings_registry.h>
#include <rex/string/text.h>

namespace dcc::keyboard {

namespace {

// For a platformer: the left hand on WASD, Space and Shift, the arrows as the
// other way to move. A jumps (and confirms in the menus, so Enter too), RT
// runs, the stick down crouches, Start pauses. The keys stay off F1 (the
// guide) and F6 (the avatar editor).
const std::vector<Binding> kBindings = {
    {"hid.keybind_a", "Space,Return"},
    {"hid.keybind_b", "Backspace"},
    {"hid.keybind_x", "E"},
    {"hid.keybind_y", "Q"},
    {"hid.keybind_left_shoulder", "1"},
    {"hid.keybind_right_shoulder", "3"},
    {"hid.keybind_left_trigger", "Control"},
    {"hid.keybind_right_trigger", "Shift"},
    {"hid.keybind_start", "Escape"},
    {"hid.keybind_back", "R,Tab"},
    {"hid.keybind_lstick_press", "C"},
    {"hid.keybind_rstick_press", "V"},
    {"hid.keybind_lstick_up", "W,Up"},
    {"hid.keybind_lstick_down", "S,Down"},
    {"hid.keybind_lstick_left", "A,Left"},
    {"hid.keybind_lstick_right", "D,Right"},
    {"hid.keybind_dpad_up", "I"},
    {"hid.keybind_dpad_down", "K"},
    {"hid.keybind_dpad_left", "J"},
    {"hid.keybind_dpad_right", "L"},
    {"hid.keybind_rstick_up", "Numpad8"},
    {"hid.keybind_rstick_down", "Numpad2"},
    {"hid.keybind_rstick_left", "Numpad4"},
    {"hid.keybind_rstick_right", "Numpad6"},
};

// The keys the port's screens can take, as ImGui sees them (the SDK feeds
// ImGui from the same keys the keyboard pad reads) and as a binding names them.
constexpr std::pair<ImGuiKey, const char*> kKeys[] = {
    {ImGuiKey_Space, "Space"},         {ImGuiKey_Enter, "Return"},
    {ImGuiKey_KeypadEnter, "Return"},  {ImGuiKey_Backspace, "Backspace"},
    {ImGuiKey_Tab, "Tab"},             {ImGuiKey_LeftShift, "Shift"},
    {ImGuiKey_RightShift, "Shift"},    {ImGuiKey_LeftCtrl, "Control"},
    {ImGuiKey_RightCtrl, "Control"},   {ImGuiKey_LeftAlt, "Alt"},
    {ImGuiKey_RightAlt, "Alt"},        {ImGuiKey_UpArrow, "Up"},
    {ImGuiKey_DownArrow, "Down"},      {ImGuiKey_LeftArrow, "Left"},
    {ImGuiKey_RightArrow, "Right"},    {ImGuiKey_Insert, "Insert"},
    {ImGuiKey_Delete, "Delete"},       {ImGuiKey_Home, "Home"},
    {ImGuiKey_End, "End"},             {ImGuiKey_PageUp, "PageUp"},
    {ImGuiKey_PageDown, "PageDown"},   {ImGuiKey_CapsLock, "CapsLock"},
    {ImGuiKey_GraveAccent, "Backtick"}, {ImGuiKey_Minus, "Minus"},
    {ImGuiKey_Equal, "Plus"},          {ImGuiKey_LeftBracket, "LBracket"},
    {ImGuiKey_RightBracket, "RBracket"}, {ImGuiKey_Backslash, "Backslash"},
    {ImGuiKey_Semicolon, "Semicolon"}, {ImGuiKey_Apostrophe, "Quote"},
    {ImGuiKey_Comma, "Comma"},         {ImGuiKey_Period, "Period"},
    {ImGuiKey_Slash, "Slash"},         {ImGuiKey_KeypadAdd, "NumpadPlus"},
    {ImGuiKey_KeypadSubtract, "NumpadMinus"}, {ImGuiKey_KeypadMultiply, "NumpadStar"},
    {ImGuiKey_KeypadDivide, "NumpadSlash"},
};

// How a binding's key reads in the guide; the rest read as their names.
constexpr std::pair<std::string_view, const char*> kShownNames[] = {
    {"Return", "Enter"},     {"Escape", "Esc"},      {"Control", "Ctrl"},
    {"PageUp", "Page Up"},   {"PageDown", "Page Down"}, {"Backtick", "`"},
    {"Minus", "-"},          {"Plus", "="},          {"LBracket", "["},
    {"RBracket", "]"},       {"Backslash", "\\"},    {"Semicolon", ";"},
    {"Quote", "'"},          {"Comma", ","},         {"Period", "."},
    {"Slash", "/"},          {"NumpadPlus", "Num +"}, {"NumpadMinus", "Num -"},
    {"NumpadStar", "Num *"}, {"NumpadSlash", "Num /"}, {"LMB", "Mouse 1"},
    {"RMB", "Mouse 2"},      {"MMB", "Mouse 3"},
};

constexpr std::pair<std::string_view, const char*> kShownNamesPt[] = {
    {"Space", "Espa\xC3\xA7o"},
    {"Up", "Seta \xE2\x86\x91"},
    {"Down", "Seta \xE2\x86\x93"},
    {"Left", "Seta \xE2\x86\x90"},
    {"Right", "Seta \xE2\x86\x92"},
    {"LMB", "Mouse esquerdo"},
    {"RMB", "Mouse direito"},
    {"MMB", "Mouse do meio"},
};

constexpr std::pair<std::string_view, const char*> kShownNamesEn[] = {
    {"Up", "\xE2\x86\x91"},
    {"Down", "\xE2\x86\x93"},
    {"Left", "\xE2\x86\x90"},
    {"Right", "\xE2\x86\x92"},
};

double Seconds() {
  static const auto start = std::chrono::steady_clock::now();
  return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

std::string_view Trim(std::string_view text) {
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
    text.remove_prefix(1);
  }
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
    text.remove_suffix(1);
  }
  return text;
}

bool SameKey(std::string_view a, std::string_view b) {
  return std::ranges::equal(a, b, [](char x, char y) {
    return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
  });
}

template <typename F>
void ForEachKey(std::string_view keys, F&& use) {
  size_t at = 0;
  while (at <= keys.size()) {
    const size_t comma = keys.find(',', at);
    const std::string_view key =
        Trim(keys.substr(at, comma == std::string_view::npos ? std::string_view::npos : comma - at));
    if (!key.empty()) {
      use(key);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    at = comma + 1;
  }
}

void Save() {
  const std::filesystem::path config = REX_PATHS().config_file.Get();
  if (auto saved = REX_SETTINGS().Save(config); !saved) {
    REXLOG_WARN("Keyboard: the keys are not saved to {}, {}", rex::string::PathToUTF8(config),
                saved.error().message);
  }
}

bool Write(const char* setting, std::string_view keys) {
  auto found = REX_SETTINGS().Find(setting);
  if (!found) {
    return false;
  }
  if (auto set = (*found)->SetText(rex::SettingLayer::kRuntime, keys); !set) {
    REXLOG_WARN("Keyboard: {} doesn't change, {}", setting, set.error().message);
    return false;
  }
  return (*found)->GetText() == keys;
}

}  // namespace

const std::vector<Binding>& Bindings() {
  return kBindings;
}

void UseDefaults() {
  auto title = [](std::string_view name, std::string_view value) {
    if (auto set = REX_SETTINGS().SetText(rex::SettingLayer::kTitle, name, value); !set) {
      REXLOG_WARN("Keyboard: {} keeps its value, {}", name, set.error().message);
    }
  };
  title("hid.mnk_mode", "true");
  for (const Binding& binding : kBindings) {
    title(binding.setting, binding.keys);
  }
}

std::string Shown(std::string_view keys, bool portuguese) {
  std::string out;
  ForEachKey(keys, [&](std::string_view key) {
    const char* name = nullptr;
    if (portuguese) {
      for (const auto& [from, to] : kShownNamesPt) {
        if (SameKey(key, from)) {
          name = to;
        }
      }
    } else {
      for (const auto& [from, to] : kShownNamesEn) {
        if (SameKey(key, from)) {
          name = to;
        }
      }
    }
    for (const auto& [from, to] : kShownNames) {
      if (!name && SameKey(key, from)) {
        name = to;
      }
    }
    if (!out.empty()) {
      out += ", ";
    }
    if (name) {
      out += name;
    } else if (key.starts_with("Numpad")) {
      out += "Num ";
      out += key.substr(6);
    } else {
      out += key;
    }
  });
  return out;
}

bool Assign(const char* setting, std::string_view key) {
  if (!Write(setting, key)) {
    return false;
  }
  // One key, one button: the others let go of it.
  for (const Binding& binding : kBindings) {
    if (std::string_view(binding.setting) == setting) {
      continue;
    }
    auto found = REX_SETTINGS().Find(binding.setting);
    if (!found) {
      continue;
    }
    const std::string keys = (*found)->GetText();
    std::string kept;
    bool dropped = false;
    ForEachKey(keys, [&](std::string_view have) {
      if (SameKey(have, key)) {
        dropped = true;
        return;
      }
      if (!kept.empty()) {
        kept += ',';
      }
      kept += have;
    });
    if (dropped) {
      Write(binding.setting, kept);
    }
  }
  Save();
  REXLOG_INFO("Keyboard: {} is {}", setting, key);
  return true;
}

void ResetAll() {
  for (const Binding& binding : kBindings) {
    Write(binding.setting, binding.keys);
  }
  Save();
  REXLOG_INFO("Keyboard: the keys are back to the port's");
}

std::string Pressed() {
  for (int key = ImGuiKey_A; key <= ImGuiKey_Z; ++key) {
    if (ImGui::IsKeyPressed(ImGuiKey(key), false)) {
      return std::string(1, char('A' + (key - ImGuiKey_A)));
    }
  }
  for (int key = ImGuiKey_0; key <= ImGuiKey_9; ++key) {
    if (ImGui::IsKeyPressed(ImGuiKey(key), false)) {
      return std::string(1, char('0' + (key - ImGuiKey_0)));
    }
  }
  for (int key = ImGuiKey_Keypad0; key <= ImGuiKey_Keypad9; ++key) {
    if (ImGui::IsKeyPressed(ImGuiKey(key), false)) {
      return "Numpad" + std::to_string(key - ImGuiKey_Keypad0);
    }
  }
  for (int key = ImGuiKey_F2; key <= ImGuiKey_F12; ++key) {
    if (key != ImGuiKey_F6 && ImGui::IsKeyPressed(ImGuiKey(key), false)) {
      return "F" + std::to_string(2 + (key - ImGuiKey_F2));
    }
  }
  for (const auto& [key, name] : kKeys) {
    if (ImGui::IsKeyPressed(key, false)) {
      return name;
    }
  }
  constexpr const char* kMouse[] = {"LMB", "RMB", "MMB", "Mouse4", "Mouse5"};
  for (int button = 0; button < 5; ++button) {
    if (ImGui::IsMouseClicked(button)) {
      return kMouse[button];
    }
  }
  return {};
}

bool InUse() {
  static double last = -1.0;
  const double now = Seconds();
  for (int key = ImGuiKey_NamedKey_BEGIN; key < ImGuiKey_GamepadStart; ++key) {
    if (ImGui::IsKeyDown(ImGuiKey(key))) {
      last = now;
      break;
    }
  }
  return last >= 0.0 && now - last < 0.3;
}

}  // namespace dcc::keyboard

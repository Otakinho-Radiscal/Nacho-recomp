// nacho-recomp: what the editor and the profile picker share to draw with
// ImGui: the fonts, textures that take new pixels, and a few shapes.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <imgui.h>

namespace dcc::ui {

// A system font (Segoe UI on Windows, DejaVu Sans or Noto Sans on Linux),
// loaded once into the ReXGlue atlas; ImGui's own font when there is none.
struct Fonts {
  ImFont* regular = nullptr;
  ImFont* bold = nullptr;
  bool fancy = false;  // has the arrows, the ellipsis and accented letters

  ImFont* Get(bool bold_face) const;
  ImVec2 Measure(bool bold_face, float size, const char* text) const;
  // |text| cut with an ellipsis to fit |room| pixels.
  std::string Fit(bool bold_face, float size, std::string text, float room) const;
};
const Fonts& LoadFonts(ImFontAtlas& atlas);

// Whether to speak Portuguese: kernel.user_language 9, or 0 (follow the host)
// with a Portuguese system language.
bool UsePortuguese(uint32_t user_language);

// An ImGui texture whose pixels are replaced as new frames come. Create and
// destroy it while the ImGui context is current (in a dialog's Draw).
class Texture {
 public:
  Texture();
  ~Texture();
  Texture(const Texture&) = delete;
  Texture& operator=(const Texture&) = delete;

  // RGBA with straight alpha, |width| x |height|.
  void Set(int width, int height, const uint8_t* rgba);
  // For a picture redrawn every frame at sizes that change: Reserve makes
  // the texture once, |width| x |height| and clear; SetPart then redraws its
  // top left corner with a picture no bigger than that (cut if it is), and
  // part() is how far across and down the picture reaches, for the UVs.
  void Reserve(int width, int height);
  void SetPart(int width, int height, const uint8_t* rgba);
  ImVec2 part() const { return part_; }
  bool ready() const { return ready_; }
  void Clear() { ready_ = false; }
  ImTextureRef ref() { return data_.GetTexRef(); }
  int width() const { return data_.Width; }
  int height() const { return data_.Height; }

 private:
  // Uploads all of it, or the top left |width| x |height|.
  void Upload(int width, int height);

  ImTextureData data_;
  bool ready_ = false;
  ImVec2 part_{1, 1};
};

// Decodes a PNG into RGBA with straight alpha. False when it isn't one.
bool DecodePng(const uint8_t* data, size_t size, int* width, int* height,
               std::vector<uint8_t>* rgba);

// A disc (or an ellipse) fading from |inner| at the centre to |outer| at the rim.
void RadialGradient(ImDrawList* dl, ImVec2 center, ImVec2 radius, ImU32 inner, ImU32 outer);

// The colours of both screens.
inline constexpr ImU32 kBackTop = IM_COL32(40, 58, 86, 255);
inline constexpr ImU32 kBackBottom = IM_COL32(12, 16, 26, 255);
inline constexpr ImU32 kTile = IM_COL32(255, 255, 255, 26);
inline constexpr ImU32 kTileFocus = IM_COL32(120, 190, 255, 210);
inline constexpr ImU32 kText = IM_COL32(236, 240, 248, 255);
inline constexpr ImU32 kTextDim = IM_COL32(170, 182, 204, 255);
inline constexpr ImU32 kTextOnFocus = IM_COL32(10, 20, 36, 255);

// A controller button as the legends draw it: a coloured pill with its name.
// Returns the width drawn.
float DrawButtonHint(ImDrawList* dl, const Fonts& fonts, float x, float cy, float scale,
                     const char* key, ImU32 colour, const char* text);

}  // namespace dcc::ui

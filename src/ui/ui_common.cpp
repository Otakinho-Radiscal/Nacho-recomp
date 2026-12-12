// nacho-recomp: what the editor and the profile picker share (see ui_common.h).

#include "ui_common.h"

#include <algorithm>
#include <cfloat>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <utility>

#include <imgui_internal.h>  // RegisterUserTexture

#if defined(_WIN32)
#include <windows.h>
#endif

// stb_image (public domain / MIT, thirdparty/stb), for PNG only and private
// to this file.
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#endif
#include <stb_image.h>
#if defined(__clang__)
#pragma clang diagnostic pop
#endif

namespace dcc::ui {

ImFont* Fonts::Get(bool bold_face) const {
  if (bold_face && bold) return bold;
  if (regular) return regular;
  return ImGui::GetFont();
}

ImVec2 Fonts::Measure(bool bold_face, float size, const char* text) const {
  return Get(bold_face)->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
}

std::string Fonts::Fit(bool bold_face, float size, std::string text, float room) const {
  const std::string ellipsis = fancy ? "\xE2\x80\xA6" : "...";
  if (Measure(bold_face, size, text.c_str()).x <= room) {
    return text;
  }
  while (!text.empty()) {
    // Cut a whole UTF-8 character.
    size_t cut = text.size() - 1;
    while (cut > 0 && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) {
      --cut;
    }
    text.erase(cut);
    if (Measure(bold_face, size, (text + ellipsis).c_str()).x <= room) {
      break;
    }
  }
  return text + ellipsis;
}

const Fonts& LoadFonts(ImFontAtlas& atlas) {
  static Fonts fonts;
  static std::once_flag once;
  std::call_once(once, [&] {
    const std::pair<const char*, const char*> candidates[] = {
#if defined(_WIN32)
        {"C:\\Windows\\Fonts\\segoeui.ttf", "C:\\Windows\\Fonts\\segoeuib.ttf"},
        {"C:\\Windows\\Fonts\\arial.ttf", "C:\\Windows\\Fonts\\arialbd.ttf"},
#else
        {"/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
         "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/TTF/DejaVuSans.ttf", "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"},
        {"/usr/share/fonts/truetype/noto/NotoSans-Regular.ttf",
         "/usr/share/fonts/truetype/noto/NotoSans-Bold.ttf"},
#endif
    };
    for (const auto& [regular, bold] : candidates) {
      std::error_code ec;
      if (!std::filesystem::exists(regular, ec)) {
        continue;
      }
      ImFontConfig config;
      config.OversampleH = 2;
      fonts.regular = atlas.AddFontFromFileTTF(regular, 18.0f, &config);
      if (std::filesystem::exists(bold, ec)) {
        fonts.bold = atlas.AddFontFromFileTTF(bold, 18.0f, &config);
      }
      fonts.fancy = fonts.regular != nullptr;
      break;
    }
  });
  return fonts;
}

bool UsePortuguese(uint32_t user_language) {
  if (user_language == 9) {
    return true;
  }
  if (user_language != 0) {
    return false;
  }
#if defined(_WIN32)
  return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_PORTUGUESE;
#else
  for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
    if (const char* value = std::getenv(name); value && *value) {
      return std::strncmp(value, "pt", 2) == 0;
    }
  }
  return false;
#endif
}

Texture::Texture() {
  ImGui::RegisterUserTexture(&data_);
}

Texture::~Texture() {
  if (ImGui::GetCurrentContext()) {
    ImGui::UnregisterUserTexture(&data_);
  }
}

void Texture::Set(int width, int height, const uint8_t* rgba) {
  if (width <= 0 || height <= 0 || !rgba) {
    return;
  }
  const size_t bytes = size_t(width) * height * 4;
  if (data_.Width != width || data_.Height != height || !data_.Pixels) {
    data_.DestroyPixels();
    data_.Format = ImTextureFormat_RGBA32;
    data_.BytesPerPixel = 4;
    data_.Width = width;
    data_.Height = height;
    data_.Pixels = static_cast<unsigned char*>(IM_ALLOC(bytes));
  }
  std::memcpy(data_.Pixels, rgba, bytes);
  part_ = {1, 1};
  Upload(width, height);
}

void Texture::Reserve(int width, int height) {
  if (width <= 0 || height <= 0 || (data_.Pixels && data_.Width == width && data_.Height == height)) {
    return;
  }
  data_.DestroyPixels();
  data_.Format = ImTextureFormat_RGBA32;
  data_.BytesPerPixel = 4;
  data_.Width = width;
  data_.Height = height;
  const size_t bytes = size_t(width) * height * 4;
  data_.Pixels = static_cast<unsigned char*>(IM_ALLOC(bytes));
  std::memset(data_.Pixels, 0, bytes);
  part_ = {0, 0};
  Upload(width, height);
  ready_ = false;  // nothing in it yet
}

void Texture::SetPart(int width, int height, const uint8_t* rgba) {
  if (!data_.Pixels || width <= 0 || height <= 0 || !rgba) {
    return;
  }
  const int w = std::min(width, data_.Width), h = std::min(height, data_.Height);
  for (int y = 0; y < h; ++y) {
    std::memcpy(data_.Pixels + size_t(y) * data_.Width * 4, rgba + size_t(y) * width * 4, size_t(w) * 4);
  }
  part_ = {float(w) / float(data_.Width), float(h) / float(data_.Height)};
  Upload(w, h);
}

void Texture::Upload(int width, int height) {
  data_.UseColors = true;
  if (data_.TexID == ImTextureID_Invalid) {
    data_.SetStatus(ImTextureStatus_WantCreate);
  } else {
    // What changed, for the backends that upload only that (SDL's renderer).
    const ImTextureRect rect = {0, 0, (unsigned short)width, (unsigned short)height};
    data_.UpdateRect = rect;
    data_.Updates.resize(0);
    data_.Updates.push_back(rect);
    data_.SetStatus(ImTextureStatus_WantUpdates);
  }
  ready_ = true;
}

bool DecodePng(const uint8_t* data, size_t size, int* width, int* height,
               std::vector<uint8_t>* rgba) {
  if (!data || size < 8 || size > size_t(INT_MAX)) {
    return false;
  }
  int w = 0, h = 0, channels = 0;
  stbi_uc* pixels = stbi_load_from_memory(data, int(size), &w, &h, &channels, 4);
  if (!pixels) {
    return false;
  }
  rgba->assign(pixels, pixels + size_t(w) * h * 4);
  stbi_image_free(pixels);
  *width = w;
  *height = h;
  return true;
}

void RadialGradient(ImDrawList* dl, ImVec2 center, ImVec2 radius, ImU32 inner, ImU32 outer) {
  constexpr int kSegments = 64;
  const ImVec2 uv = dl->_Data->TexUvWhitePixel;
  dl->PrimReserve(kSegments * 3, kSegments + 1);
  const ImDrawIdx base = ImDrawIdx(dl->_VtxCurrentIdx);
  dl->PrimWriteVtx(center, uv, inner);
  for (int i = 0; i < kSegments; ++i) {
    const float a = 6.2831853f * i / kSegments;
    dl->PrimWriteVtx({center.x + std::cos(a) * radius.x, center.y + std::sin(a) * radius.y}, uv,
                     outer);
  }
  for (int i = 0; i < kSegments; ++i) {
    dl->PrimWriteIdx(base);
    dl->PrimWriteIdx(ImDrawIdx(base + 1 + i));
    dl->PrimWriteIdx(ImDrawIdx(base + 1 + (i + 1) % kSegments));
  }
}

float DrawButtonHint(ImDrawList* dl, const Fonts& fonts, float x, float cy, float scale,
                     const char* key, ImU32 colour, const char* text) {
  const float start = x;
  const ImVec2 k = fonts.Measure(true, 12 * scale, key);
  const float bh = k.y + 6 * scale;
  const float bw = std::max(bh, k.x + 12 * scale);
  dl->AddRectFilled({x, cy - bh / 2}, {x + bw, cy + bh / 2}, colour, bh / 2);
  dl->AddText(fonts.Get(true), 12 * scale, {x + (bw - k.x) / 2, cy - k.y / 2}, IM_COL32_WHITE,
              key);
  x += bw + 8 * scale;
  const ImVec2 t = fonts.Measure(false, 14 * scale, text);
  dl->AddText(fonts.Get(false), 14 * scale, {x, cy - t.y / 2}, kText, text);
  return x + t.x - start;
}

}  // namespace dcc::ui

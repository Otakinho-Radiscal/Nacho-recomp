// nacho-recomp: the look of the Xbox 360 guide, in plain ImGui.
//
// The guide (src/guide) and the launcher (launcher/) draw with these: the
// slate blade with its spine, the other blades as pages fanned out behind it,
// the bar of lime glass on the focused row, the glassy face buttons and the
// pictograms. Nothing here needs ReXGlue.

#pragma once

#include <algorithm>
#include <cmath>

#include <imgui.h>

#include "ui_common.h"

namespace dcc::ui {

inline ImU32 Rgba(int r, int g, int b, float a = 1.0f) {
  return IM_COL32(r, g, b, int(std::clamp(a, 0.0f, 1.0f) * 255.0f + 0.5f));
}

// The size of a layout pixel and how opaque everything is (while fading in or
// out): what every shape below is drawn with.
struct Pen {
  float scale = 1.0f;
  float alpha = 1.0f;

  float S(float v) const { return v * scale; }
  ImU32 C(int r, int g, int b, float a = 1.0f) const { return Rgba(r, g, b, a * alpha); }
};

// A rounded rectangle with a vertical gradient.
void GradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom, float rounding,
                  ImDrawFlags flags = 0);

// Text turned a quarter clockwise around |center|: it reads top to bottom.
void VerticalText(ImDrawList* dl, ImFont* font, float size, ImVec2 center, ImU32 colour,
                  const char* text);

// A controller's face button (A, B, X or Y): a glassy coloured dome with a
// dark rim and its letter pressed into it.
void ButtonGlyph(ImDrawList* dl, const Fonts& fonts, ImVec2 c, float r, char letter, float alpha);

// The same button as it sits on the controller: a gem of coloured glass in
// its black ring, with a gloss and a glint. Holds its own on light backdrops.
void ControllerButton(ImDrawList* dl, const Fonts& fonts, ImVec2 c, float r, char letter, float alpha);

// The small drawings at the end of a row.
enum class Pictogram { kNone, kPlay, kTrophy, kShirt, kPerson, kGear, kPower, kPicture, kLock,
                       kFolder, kHammer, kRefresh, kDisc, kPage, kAlert };
void DrawPictogram(ImDrawList* dl, Pictogram kind, ImVec2 c, float size, ImU32 ink);

// The focused row: a square bar of lime glass, lighter on its top half, with
// a dark outline and a lit top edge.
void FocusBar(ImDrawList* dl, const Pen& pen, ImVec2 a, ImVec2 b);

// The blade: a hard shadow, the slate panel with a bevelled edge and a sheen,
// and the darker spine down its left |spine| pixels, with a groove.
void DrawBladePanel(ImDrawList* dl, const Pen& pen, ImVec2 p0, ImVec2 p1, float spine);

// Which controller this is: a ring in four quarters around |center|, |player|'s
// lit (0 is player 1, the top left), as the guide's spine showed.
void DrawPlayerRing(ImDrawList* dl, const Pen& pen, ImVec2 center, float radius, int player);

// Another blade, as a page fanned out behind the panel: from its |outer| edge
// (which bows out) to |inner| under the panel, |y0| to |y1|, with |title| read
// top to bottom in the part that shows. Returns where that part is.
ImVec4 DrawBladeCard(ImDrawList* dl, const Pen& pen, const Fonts& fonts, float outer, float inner,
                     float y0, float y1, bool left, const char* title);

}  // namespace dcc::ui

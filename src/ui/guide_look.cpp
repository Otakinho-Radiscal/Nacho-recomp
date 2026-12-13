// nacho-recomp: the look of the Xbox 360 guide, in plain ImGui (see guide_look.h).

#include "guide_look.h"

#include <algorithm>
#include <cfloat>

#include <imgui_internal.h>  // ShadeVertsLinearColorGradientKeepAlpha

namespace dcc::ui {

// A rounded rectangle with a vertical gradient.
void GradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom, float rounding,
                  ImDrawFlags flags) {
  const int start = dl->VtxBuffer.Size;
  dl->AddRectFilled(a, b, top, rounding, flags);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, dl->VtxBuffer.Size, {a.x, a.y},
                                                {a.x, b.y}, top, bottom);
}

// Text turned a quarter clockwise around |center|: it reads top to bottom.
void VerticalText(ImDrawList* dl, ImFont* font, float size, ImVec2 center, ImU32 colour,
                  const char* text) {
  const ImVec2 ts = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
  const int start = dl->VtxBuffer.Size;
  dl->PushClipRectFullScreen();
  dl->AddText(font, size, {std::floor(center.x - ts.x / 2), std::floor(center.y - ts.y / 2)},
              colour, text);
  dl->PopClipRect();
  for (int i = start; i < dl->VtxBuffer.Size; ++i) {
    ImVec2& p = dl->VtxBuffer[i].pos;
    const float dx = p.x - center.x;
    const float dy = p.y - center.y;
    p = {center.x - dy, center.y + dx};
  }
}

// A controller's face button as the guide drew them: a glassy coloured dome
// with a dark rim, light gathering at its top and bottom, and its letter
// pressed into it.
void ButtonGlyph(ImDrawList* dl, const Fonts& fonts, ImVec2 c, float r, char letter, float alpha) {
  float cr = 156, cg = 204, cb = 38;  // A
  switch (letter) {
    case 'B': cr = 202, cg = 38, cb = 54; break;
    case 'X': cr = 44, cg = 116, cb = 226; break;
    case 'Y': cr = 240, cg = 210, cb = 28; break;
    default: break;
  }
  auto shade = [&](float k, float a = 1.0f) {
    return Rgba(int(std::min(255.0f, cr * k)), int(std::min(255.0f, cg * k)),
                int(std::min(255.0f, cb * k)), a * alpha);
  };
  // Its shadow, a thin rim, then the dome, bright almost to the edge.
  dl->AddCircleFilled({c.x, c.y + r * 0.12f}, r * 1.05f, Rgba(0, 0, 0, 0.45f * alpha), 32);
  dl->AddCircleFilled(c, r, shade(0.45f), 32);
  RadialGradient(dl, c, {r * 0.9f, r * 0.9f}, shade(1.22f), shade(0.82f));
  // Light through the bottom of the glass, and a gloss across the top.
  RadialGradient(dl, {c.x, c.y + r * 0.45f}, {r * 0.6f, r * 0.32f}, shade(1.45f, 0.55f),
                          shade(1.2f, 0.0f));
  RadialGradient(dl, {c.x, c.y - r * 0.48f}, {r * 0.62f, r * 0.34f},
                          Rgba(255, 255, 255, 0.5f * alpha), Rgba(255, 255, 255, 0.0f));
  // The letter, pressed in and in a tone of the button: dark on A, X and Y,
  // light on B.
  const char text[2] = {letter, 0};
  const float size = r * 1.45f;
  const ImVec2 ts = fonts.Measure(false, size, text);
  const ImVec2 at = {std::floor(c.x - ts.x / 2), std::floor(c.y - ts.y / 2)};
  const ImU32 ink = letter == 'B' ? Rgba(255, 178, 178, 0.9f * alpha) : shade(0.48f, 0.9f);
  const ImU32 edge = letter == 'B' ? shade(0.55f, 0.6f) : shade(1.5f, 0.5f);
  dl->AddText(fonts.Get(false), size, {at.x, at.y + std::max(1.0f, r * 0.08f)}, edge, text);
  dl->AddText(fonts.Get(false), size, at, ink, text);
}

namespace {

// Fades the vertices from |start| on from |top| opacity at |y0| to |bottom|
// at |y1|, keeping their colour.
void FadeDown(ImDrawList* dl, int start, float y0, float y1, float top, float bottom) {
  for (int i = start; i < dl->VtxBuffer.Size; ++i) {
    ImDrawVert& v = dl->VtxBuffer[i];
    const float t = std::clamp((v.pos.y - y0) / std::max(1.0f, y1 - y0), 0.0f, 1.0f);
    const float a = float((v.col >> IM_COL32_A_SHIFT) & 0xFF) / 255.0f * (top + (bottom - top) * t);
    v.col = (v.col & ~IM_COL32_A_MASK) | (ImU32(a * 255.0f + 0.5f) << IM_COL32_A_SHIFT);
  }
}

}  // namespace

// A face button as it sits on the controller: a gem of coloured glass in its
// black ring, lit from inside, a gloss over its top and its letter cut into it.
void ControllerButton(ImDrawList* dl, const Fonts& fonts, ImVec2 c, float r, char letter, float alpha) {
  float cr = 120, cg = 190, cb = 24;  // A
  switch (letter) {
    case 'B': cr = 214, cg = 30, cb = 40; break;
    case 'X': cr = 30, cg = 110, cb = 230; break;
    case 'Y': cr = 246, cg = 196, cb = 14; break;
    default: break;
  }
  auto shade = [&](float k, float a = 1.0f) {
    return Rgba(int(std::min(255.0f, cr * k)), int(std::min(255.0f, cg * k)),
                int(std::min(255.0f, cb * k)), a * alpha);
  };
  const int segments = std::clamp(int(r * 2.0f), 24, 64);

  // Its shadow on the screen, and the black ring it sits in, lit from above.
  dl->AddCircleFilled({c.x, c.y + r * 0.2f}, r * 1.3f, Rgba(0, 0, 0, 0.14f * alpha), segments);
  dl->AddCircleFilled({c.x, c.y + r * 0.12f}, r * 1.2f, Rgba(0, 0, 0, 0.22f * alpha), segments);
  int start = dl->VtxBuffer.Size;
  dl->AddCircleFilled(c, r * 1.17f, Rgba(255, 255, 255, alpha), segments);
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, dl->VtxBuffer.Size, {c.x, c.y - r * 1.17f},
                                                {c.x, c.y + r * 1.17f}, Rgba(92, 96, 104), Rgba(8, 9, 11));
  dl->AddCircleFilled(c, r * 1.04f, Rgba(10, 11, 13, alpha), segments);

  // The glass: deep at its edge, bright where the light comes through at the
  // bottom.
  dl->AddCircleFilled(c, r, shade(0.42f), segments);
  RadialGradient(dl, {c.x, c.y + r * 0.08f}, {r * 0.94f, r * 0.9f}, shade(1.08f), shade(0.62f));
  RadialGradient(dl, {c.x, c.y + r * 0.52f}, {r * 0.66f, r * 0.36f}, shade(1.7f, 0.85f), shade(1.3f, 0.0f));

  // The letter, cut in: its colour from the glass, a lit edge under it.
  const char text[2] = {letter, 0};
  const float size = r * 1.36f;
  const ImVec2 ts = fonts.Measure(true, size, text);
  const ImVec2 at = {std::round(c.x - ts.x / 2), std::round(c.y - ts.y / 2 + r * 0.02f)};
  const bool light = letter == 'B' || letter == 'X';
  const ImU32 ink = light ? Rgba(255, 236, 236, 0.92f * alpha) : shade(0.34f, 0.95f);
  const ImU32 edge = light ? shade(0.4f, 0.75f) : shade(1.75f, 0.7f);
  const float lift = std::max(1.0f, r * 0.07f);
  dl->AddText(fonts.Get(true), size, {at.x, at.y + lift}, edge, text);
  dl->AddText(fonts.Get(true), size, at, ink, text);

  // The gloss: a cap of light over its top half, clear at its lower edge, and
  // a glint where the lamp is.
  start = dl->VtxBuffer.Size;
  dl->AddEllipseFilled({c.x, c.y - r * 0.4f}, {r * 0.78f, r * 0.52f}, Rgba(255, 255, 255, alpha), 0.0f,
                       segments);
  FadeDown(dl, start, c.y - r * 0.92f, c.y + r * 0.06f, 0.62f, 0.0f);
  dl->AddEllipseFilled({c.x - r * 0.34f, c.y - r * 0.6f}, {r * 0.17f, r * 0.1f},
                       Rgba(255, 255, 255, 0.85f * alpha), -0.5f, 12);
}

void DrawPictogram(ImDrawList* dl, Pictogram kind, ImVec2 c, float size, ImU32 ink) {
  const float u = size;
  switch (kind) {
    case Pictogram::kPlay:
      dl->AddTriangleFilled({c.x - 0.28f * u, c.y - 0.36f * u}, {c.x + 0.36f * u, c.y},
                            {c.x - 0.28f * u, c.y + 0.36f * u}, ink);
      break;
    case Pictogram::kTrophy:
      dl->AddRectFilled({c.x - 0.32f * u, c.y - 0.44f * u}, {c.x + 0.32f * u, c.y - 0.02f * u}, ink,
                        0.3f * u, ImDrawFlags_RoundCornersBottom);
      dl->AddCircle({c.x - 0.36f * u, c.y - 0.26f * u}, 0.13f * u, ink, 12, 0.08f * u);
      dl->AddCircle({c.x + 0.36f * u, c.y - 0.26f * u}, 0.13f * u, ink, 12, 0.08f * u);
      dl->AddRectFilled({c.x - 0.07f * u, c.y - 0.04f * u}, {c.x + 0.07f * u, c.y + 0.24f * u}, ink);
      dl->AddRectFilled({c.x - 0.26f * u, c.y + 0.24f * u}, {c.x + 0.26f * u, c.y + 0.38f * u}, ink,
                        0.04f * u);
      break;
    case Pictogram::kShirt:
      // The body, the shoulders and each sleeve (the shirt isn't convex).
      dl->AddRectFilled({c.x - 0.26f * u, c.y - 0.33f * u}, {c.x + 0.26f * u, c.y + 0.40f * u}, ink);
      dl->AddQuadFilled({c.x - 0.14f * u, c.y - 0.40f * u}, {c.x - 0.48f * u, c.y - 0.22f * u},
                        {c.x - 0.36f * u, c.y + 0.00f * u}, {c.x - 0.20f * u, c.y - 0.10f * u},
                        ink);
      dl->AddQuadFilled({c.x + 0.14f * u, c.y - 0.40f * u}, {c.x + 0.20f * u, c.y - 0.10f * u},
                        {c.x + 0.36f * u, c.y + 0.00f * u}, {c.x + 0.48f * u, c.y - 0.22f * u},
                        ink);
      dl->AddRectFilled({c.x - 0.14f * u, c.y - 0.40f * u}, {c.x + 0.14f * u, c.y - 0.30f * u}, ink);
      break;
    case Pictogram::kPerson:
      dl->AddCircleFilled({c.x, c.y - 0.2f * u}, 0.18f * u, ink, 20);
      dl->PathArcTo({c.x, c.y + 0.42f * u}, 0.38f * u, 3.14159f, 6.28318f, 20);
      dl->PathFillConvex(ink);
      break;
    case Pictogram::kGear:
      for (int i = 0; i < 8; ++i) {
        const float a = float(i) * 0.785398f;
        const float ca = std::cos(a), sa = std::sin(a);
        auto at = [&](float along, float across) {
          return ImVec2{c.x + ca * along - sa * across, c.y + sa * along + ca * across};
        };
        dl->AddQuadFilled(at(0.26f * u, -0.08f * u), at(0.44f * u, -0.06f * u),
                          at(0.44f * u, 0.06f * u), at(0.26f * u, 0.08f * u), ink);
      }
      dl->AddCircle(c, 0.24f * u, ink, 24, 0.14f * u);
      break;
    case Pictogram::kPower:
      dl->PathArcTo(c, 0.32f * u, -1.5708f + 0.7f, 4.7124f - 0.7f, 24);
      dl->PathStroke(ink, 0, 0.11f * u);
      dl->AddLine({c.x, c.y - 0.46f * u}, {c.x, c.y - 0.06f * u}, ink, 0.11f * u);
      break;
    case Pictogram::kPicture: {
      // A framed portrait: the frame, then a head and shoulders cut off by it.
      const float half = 0.38f * u, edge = 0.08f * u;
      dl->AddRect({c.x - half, c.y - half}, {c.x + half, c.y + half}, ink, 0.06f * u, 0, edge);
      dl->AddCircleFilled({c.x, c.y - 0.06f * u}, 0.13f * u, ink, 16);
      dl->PushClipRect({c.x - half, c.y - half}, {c.x + half, c.y + half - edge * 0.5f}, true);
      dl->AddEllipseFilled({c.x, c.y + 0.34f * u}, {0.24f * u, 0.2f * u}, ink, 0.0f, 20);
      dl->PopClipRect();
      break;
    }
    case Pictogram::kLock:
      dl->PathArcTo({c.x, c.y - 0.08f * u}, 0.17f * u, 3.14159f, 6.28318f, 14);
      dl->PathStroke(ink, 0, 0.08f * u);
      dl->AddLine({c.x - 0.17f * u, c.y - 0.08f * u}, {c.x - 0.17f * u, c.y + 0.02f * u}, ink,
                  0.08f * u);
      dl->AddLine({c.x + 0.17f * u, c.y - 0.08f * u}, {c.x + 0.17f * u, c.y + 0.02f * u}, ink,
                  0.08f * u);
      dl->AddRectFilled({c.x - 0.28f * u, c.y}, {c.x + 0.28f * u, c.y + 0.38f * u}, ink,
                        0.05f * u);
      break;
    case Pictogram::kFolder:
      dl->AddRectFilled({c.x - 0.42f * u, c.y - 0.32f * u}, {c.x - 0.04f * u, c.y - 0.16f * u}, ink,
                        0.05f * u, ImDrawFlags_RoundCornersTop);
      dl->AddRectFilled({c.x - 0.42f * u, c.y - 0.22f * u}, {c.x + 0.42f * u, c.y + 0.34f * u}, ink,
                        0.05f * u);
      break;
    case Pictogram::kHammer: {
      // The handle up and to the right, the head across its top.
      const ImVec2 d = {0.7071f, -0.7071f}, n = {0.7071f, 0.7071f};
      const ImVec2 h = {c.x + d.x * 0.16f * u, c.y + d.y * 0.16f * u};
      dl->AddLine({c.x - d.x * 0.46f * u, c.y - d.y * 0.46f * u}, h, ink, 0.13f * u);
      auto at = [&](float across, float along) {
        return ImVec2{h.x + n.x * across + d.x * along, h.y + n.y * across + d.y * along};
      };
      dl->AddQuadFilled(at(-0.34f * u, -0.02f * u), at(0.30f * u, -0.02f * u),
                        at(0.30f * u, 0.22f * u), at(-0.34f * u, 0.22f * u), ink);
      break;
    }
    case Pictogram::kRefresh: {
      // Three quarters of a circle, with an arrowhead where it ends.
      const float r = 0.30f * u;
      dl->PathArcTo(c, r, -1.2f, 4.0f, 24);
      dl->PathStroke(ink, 0, 0.11f * u);
      const ImVec2 tip = {c.x + std::cos(-1.2f) * r, c.y + std::sin(-1.2f) * r};
      dl->AddTriangleFilled({tip.x - 0.20f * u, tip.y - 0.10f * u}, {tip.x + 0.12f * u, tip.y - 0.16f * u},
                            {tip.x + 0.02f * u, tip.y + 0.16f * u}, ink);
      break;
    }
    case Pictogram::kDisc:
      dl->AddCircle(c, 0.36f * u, ink, 32, 0.12f * u);
      dl->AddCircleFilled(c, 0.10f * u, ink, 16);
      break;
    case Pictogram::kPage: {
      // A sheet with its corner folded down, and three lines written on it.
      const float l = c.x - 0.30f * u, r = c.x + 0.30f * u, t = c.y - 0.40f * u, b = c.y + 0.40f * u;
      const float fold = 0.20f * u;
      dl->PathLineTo({l, t});
      dl->PathLineTo({r - fold, t});
      dl->PathLineTo({r, t + fold});
      dl->PathLineTo({r, b});
      dl->PathLineTo({l, b});
      dl->PathStroke(ink, ImDrawFlags_Closed, 0.08f * u);
      dl->AddTriangleFilled({r - fold, t}, {r, t + fold}, {r - fold, t + fold}, ink);
      for (int i = 0; i < 3; ++i) {
        const float y = c.y - 0.04f * u + float(i) * 0.15f * u;
        dl->AddLine({l + 0.13f * u, y}, {r - 0.13f * u, y}, ink, 0.07f * u);
      }
      break;
    }
    case Pictogram::kAlert:
      // An exclamation mark in a ring.
      dl->AddCircle(c, 0.38f * u, ink, 32, 0.09f * u);
      dl->AddRectFilled({c.x - 0.055f * u, c.y - 0.23f * u}, {c.x + 0.055f * u, c.y + 0.07f * u}, ink,
                        0.03f * u);
      dl->AddCircleFilled({c.x, c.y + 0.18f * u}, 0.065f * u, ink, 12);
      break;
    default:
      break;
  }
}

void FocusBar(ImDrawList* dl, const Pen& pen, ImVec2 a, ImVec2 b) {
  const float mid = std::floor((a.y + b.y) / 2);
  dl->AddRectFilled({a.x - pen.S(1), a.y - pen.S(1)}, {b.x + pen.S(1), b.y + pen.S(1)},
                    pen.C(30, 46, 10, 0.95f));
  GradientRect(dl, a, {b.x, mid}, pen.C(166, 206, 78), pen.C(134, 182, 50), 0);
  GradientRect(dl, {a.x, mid}, b, pen.C(104, 152, 28), pen.C(88, 136, 18), 0);
  dl->AddLine({a.x, a.y + pen.S(0.5f)}, {b.x, a.y + pen.S(0.5f)}, pen.C(220, 246, 170, 0.95f),
              std::max(1.0f, pen.S(1)));
}

void DrawBladePanel(ImDrawList* dl, const Pen& pen, ImVec2 p0, ImVec2 p1, float spine) {
  const float r = pen.S(4);
  // A hard shadow, then the slate panel with a bevelled edge: dark outside,
  // light inside.
  dl->AddRectFilled({p0.x - pen.S(2), p0.y}, {p1.x + pen.S(4), p1.y + pen.S(6)},
                    pen.C(0, 0, 0, 0.45f), r);
  GradientRect(dl, p0, p1, pen.C(80, 90, 102), pen.C(58, 66, 77), r);
  dl->AddRect({p0.x - pen.S(1), p0.y - pen.S(1)}, {p1.x + pen.S(1), p1.y + pen.S(1)},
              pen.C(16, 20, 26, 0.9f), r, 0, std::max(1.0f, pen.S(1)));
  dl->AddRect(p0, p1, pen.C(158, 166, 178), r, 0, std::max(1.0f, pen.S(2)));
  // A sheen across the top of the panel.
  dl->AddRectFilledMultiColor({p0.x + pen.S(48), p0.y + pen.S(2)}, {p1.x - pen.S(2), p0.y + pen.S(90)},
                              pen.C(255, 255, 255, 0.06f), pen.C(255, 255, 255, 0.06f),
                              pen.C(255, 255, 255, 0.0f), pen.C(255, 255, 255, 0.0f));
  // The spine, and a groove between it and the rows.
  const ImVec2 s0 = {p0.x + pen.S(1), p0.y + pen.S(1)};
  const ImVec2 s1 = {p0.x + spine, p1.y - pen.S(1)};
  GradientRect(dl, {s0.x + pen.S(1), s0.y + pen.S(1)}, {s1.x, s1.y - pen.S(1)}, pen.C(64, 72, 84),
               pen.C(48, 55, 65), pen.S(3), ImDrawFlags_RoundCornersLeft);
  dl->AddLine({s1.x, s0.y + pen.S(1)}, {s1.x, s1.y - pen.S(1)}, pen.C(28, 33, 40),
              std::max(1.0f, pen.S(1.5f)));
  dl->AddLine({s1.x + pen.S(1.5f), s0.y + pen.S(1)}, {s1.x + pen.S(1.5f), s1.y - pen.S(1)},
              pen.C(110, 120, 132), std::max(1.0f, pen.S(1)));
}

void DrawPlayerRing(ImDrawList* dl, const Pen& pen, ImVec2 center, float radius, int player) {
  constexpr float kQuarter = 1.5708f, kGap = 0.3f;
  // Player 1 top left, 2 top right, 3 bottom left, 4 bottom right.
  constexpr float kStarts[4] = {3.14159f, 4.71239f, 1.5708f, 0.0f};
  for (int q = 0; q < 4; ++q) {
    dl->PathArcTo(center, radius, kStarts[q] + kGap / 2, kStarts[q] + kQuarter - kGap / 2, 10);
    dl->PathStroke(q == player ? pen.C(156, 206, 52) : pen.C(112, 120, 132), 0, radius * 0.34f);
  }
}

ImVec4 DrawBladeCard(ImDrawList* dl, const Pen& pen, const Fonts& fonts, float outer, float inner,
                     float y0, float y1, bool left, const char* title) {
  const float w = std::fabs(inner - outer) - pen.S(12);  // the part that shows
  const float r = pen.S(7), bulge = pen.S(4);
  const float dir = left ? -1.0f : 1.0f;  // outwards
  // Clockwise on screen, as filling wants.
  auto outline = [&] {
    if (left) {
      dl->PathLineTo({inner, y1});
      dl->PathArcTo({outer + r, y1 - r}, r, 1.5708f, 3.14159f, 8);
      dl->PathBezierQuadraticCurveTo({outer + dir * bulge, (y0 + y1) / 2}, {outer, y0 + r}, 12);
      dl->PathArcTo({outer + r, y0 + r}, r, 3.14159f, 4.71239f, 8);
      dl->PathLineTo({inner, y0});
    } else {
      dl->PathLineTo({inner, y0});
      dl->PathArcTo({outer - r, y0 + r}, r, -1.5708f, 0.0f, 8);
      dl->PathBezierQuadraticCurveTo({outer + dir * bulge, (y0 + y1) / 2}, {outer, y1 - r}, 12);
      dl->PathArcTo({outer - r, y1 - r}, r, 0.0f, 1.5708f, 8);
      dl->PathLineTo({inner, y1});
    }
  };
  // A shadow on what lies behind.
  dl->AddRectFilled({std::min(outer, inner) - pen.S(2), y0 + pen.S(3)},
                    {std::max(outer, inner) + pen.S(2), y1 + pen.S(4)}, pen.C(0, 0, 0, 0.25f), r);
  const int start = dl->VtxBuffer.Size;
  outline();
  dl->PathFillConvex(pen.C(236, 236, 238));
  // Light at the outer edge, darker towards the fold under the nearer page.
  ImGui::ShadeVertsLinearColorGradientKeepAlpha(dl, start, dl->VtxBuffer.Size, {outer, 0},
                                                {inner, 0}, pen.C(242, 242, 244),
                                                pen.C(176, 178, 182));
  outline();
  dl->PathStroke(pen.C(112, 114, 120), ImDrawFlags_Closed, std::max(1.0f, pen.S(1.3f)));
  // A highlight down the outer edge.
  dl->AddLine({outer - dir * pen.S(3), y0 + r}, {outer - dir * pen.S(3), y1 - r},
              pen.C(255, 255, 255, 0.55f), std::max(1.0f, pen.S(1)));
  const float vx0 = left ? outer : outer - w;
  const float vx1 = left ? outer + w : outer;
  VerticalText(dl, fonts.Get(true), pen.S(19), {(vx0 + vx1) / 2, (y0 + y1) / 2},
               pen.C(110, 112, 118), title);
  return ImVec4(vx0, y0, vx1, y1);
}

}  // namespace dcc::ui

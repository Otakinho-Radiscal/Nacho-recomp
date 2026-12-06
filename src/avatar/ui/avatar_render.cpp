/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2026 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * nacho-recomp: from Kixenia's src/xenia/ui/console_avatar_wx.cc, drawing into
 * a plain RGBA buffer instead of a wxImage (see src/avatar/LICENSE.kixenia).
 */

#include "avatar_render.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <thread>
#include <vector>


namespace xe {
namespace ui {

namespace {

using kernel::xam::avatar::HostAvatar;
using kernel::xam::avatar::HostAvatarBone;
using kernel::xam::avatar::HostAvatarMesh;

constexpr double kPi = 3.14159265358979323846;

struct V3 {
  double x = 0, y = 0, z = 0;
  V3() = default;
  V3(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
  V3 operator+(const V3& o) const { return {x + o.x, y + o.y, z + o.z}; }
  V3 operator-(const V3& o) const { return {x - o.x, y - o.y, z - o.z}; }
  V3 operator*(double s) const { return {x * s, y * s, z * s}; }
};
double Dot(const V3& a, const V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 Normalize(const V3& v) {
  const double l = std::sqrt(Dot(v, v));
  return l > 1e-12 ? v * (1.0 / l) : V3(0, 0, 1);
}

struct Mat3 {
  double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
  V3 operator*(const V3& v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
            m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
  }
  Mat3 operator*(const Mat3& o) const {
    Mat3 r;
    for (int i = 0; i < 3; ++i) {
      for (int j = 0; j < 3; ++j) {
        r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] +
                    m[i][2] * o.m[2][j];
      }
    }
    return r;
  }
};

Mat3 Transpose(const Mat3& a) {
  Mat3 r;
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      r.m[i][j] = a.m[j][i];
    }
  }
  return r;
}

struct Quat {
  double x = 0, y = 0, z = 0, w = 1;
};

Mat3 QuatToMat(const Quat& q_in) {
  const double l =
      std::sqrt(q_in.x * q_in.x + q_in.y * q_in.y + q_in.z * q_in.z +
                q_in.w * q_in.w);
  if (l < 1e-12) {
    return {};
  }
  const double x = q_in.x / l, y = q_in.y / l, z = q_in.z / l,
               w = q_in.w / l;
  Mat3 r;
  r.m[0][0] = 1 - 2 * (y * y + z * z);
  r.m[0][1] = 2 * (x * y - z * w);
  r.m[0][2] = 2 * (x * z + y * w);
  r.m[1][0] = 2 * (x * y + z * w);
  r.m[1][1] = 1 - 2 * (x * x + z * z);
  r.m[1][2] = 2 * (y * z - x * w);
  r.m[2][0] = 2 * (x * z - y * w);
  r.m[2][1] = 2 * (y * z + x * w);
  r.m[2][2] = 1 - 2 * (x * x + y * y);
  return r;
}

// Between two key frames: normalized linear, the shorter way round.
Quat Nlerp(const Quat& a, Quat b, double t) {
  if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) {
    b = {-b.x, -b.y, -b.z, -b.w};
  }
  return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
          a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
}

// Rotation of |angle| radians about the unit |axis|.
Mat3 AxisAngle(const V3& axis_in, double angle) {
  const V3 a = Normalize(axis_in);
  const double c = std::cos(angle), s = std::sin(angle), t = 1 - c;
  Mat3 r;
  r.m[0][0] = t * a.x * a.x + c;
  r.m[0][1] = t * a.x * a.y - s * a.z;
  r.m[0][2] = t * a.x * a.z + s * a.y;
  r.m[1][0] = t * a.x * a.y + s * a.z;
  r.m[1][1] = t * a.y * a.y + c;
  r.m[1][2] = t * a.y * a.z - s * a.x;
  r.m[2][0] = t * a.x * a.z - s * a.y;
  r.m[2][1] = t * a.y * a.z + s * a.x;
  r.m[2][2] = t * a.z * a.z + c;
  return r;
}

struct Rgb {
  float r = 0, g = 0, b = 0;
};
Rgb operator+(const Rgb& a, const Rgb& b) { return {a.r + b.r, a.g + b.g, a.b + b.b}; }
Rgb operator*(const Rgb& a, float s) { return {a.r * s, a.g * s, a.b * s}; }
Rgb operator*(const Rgb& a, const Rgb& b) { return {a.r * b.r, a.g * b.g, a.b * b.b}; }
Rgb Lerp(const Rgb& a, const Rgb& b, float t) { return a + (b + a * -1.0f) * t; }

struct Rgba {
  float r = 0, g = 0, b = 0, a = 0;
};

struct Texture {
  int w = 0, h = 0;
  std::vector<uint8_t> rgba;

  // Bilinear. Wrapping, or with a transparent border: outside [0, 1] there
  // is nothing, as for the face's features, whose texture covers only the
  // part of the head around them and would otherwise repeat over the rest.
  Rgba Sample(float u, float v, bool border = false) const {
    if (rgba.empty() || !std::isfinite(u) || !std::isfinite(v)) {
      return {};
    }
    if (!border) {
      u -= std::floor(u);
      v -= std::floor(v);
    }
    const float fx = u * w - 0.5f;
    const float fy = v * h - 0.5f;
    if (fx < -1 || fy < -1 || fx > w || fy > h) {
      return {};
    }
    const int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
    const float tx = fx - x0, ty = fy - y0;
    // Past the edge, the edge's colour with no alpha: the colour of a
    // feature fades out there without darkening.
    auto at = [this, border](int x, int y, float* alpha) -> const uint8_t* {
      if (border) {
        if (x < 0 || y < 0 || x >= w || y >= h) {
          *alpha = 0;
        }
        x = std::clamp(x, 0, w - 1);
        y = std::clamp(y, 0, h - 1);
      } else {
        x = ((x % w) + w) % w;
        y = ((y % h) + h) % h;
      }
      return &rgba[(size_t(y) * w + x) * 4];
    };
    float alpha[4] = {1, 1, 1, 1};
    const uint8_t* p[4] = {at(x0, y0, &alpha[0]), at(x0 + 1, y0, &alpha[1]),
                           at(x0, y0 + 1, &alpha[2]),
                           at(x0 + 1, y0 + 1, &alpha[3])};
    const float wgt[4] = {(1 - tx) * (1 - ty), tx * (1 - ty), (1 - tx) * ty,
                          tx * ty};
    Rgba out;
    for (int i = 0; i < 4; ++i) {
      out.r += p[i][0] * wgt[i];
      out.g += p[i][1] * wgt[i];
      out.b += p[i][2] * wgt[i];
      out.a += p[i][3] * wgt[i] * alpha[i];
    }
    constexpr float k = 1.0f / 255.0f;
    return {out.r * k, out.g * k, out.b * k, out.a * k};
  }
};

// A texture a mesh reads: which of the component's, through which set of
// texture coordinates.
struct Binding {
  const Texture* texture = nullptr;
  int uv = 0;
  bool border = false;  // see Texture::Sample
  bool valid() const { return texture && !texture->rgba.empty(); }
};

// The head's layers in the order the editor's shader blends them, by the
// material subset ids xam gives them (0x81632F08), and the colour (manifest
// colour subset id, 0xD + the manifest's colour index) each one tints its
// red channel with. Which face texture fills which subsets is
// kFaceSlotSubsets in xam_avatar_assets.cc: the eyes (mask 0x2000) fill 9
// and A, the eyebrows (0x4000) 7 and 8.
enum class LayerKind { kBase, kRedOnly, kTinted };
struct LayerSpec {
  uint32_t subset_ids[2];
  uint32_t colour_id;
  LayerKind kind;
};
constexpr LayerSpec kHeadLayers[] = {
    {{0x5, 0}, 0x14, LayerKind::kBase},     // tf0: colours 7 and 8, skin
    {{0xB, 0}, 0x12, LayerKind::kRedOnly},  // tf5
    {{0xC, 0}, 0x0F, LayerKind::kTinted},   // tf4: the mouth, lips
    {{0x7, 0x8}, 0x11, LayerKind::kTinted},  // tf3: the eyebrows, their colour
    {{0x6, 0}, 0x13, LayerKind::kTinted},   // tf1: facial hair
    {{0x9, 0xA}, 0x10, LayerKind::kTinted},  // tf2: the eyes, eye colour
};

struct Material {
  bool head = false;
  // Clothes and body.
  Binding diffuse, mask, decal;
  Rgb colours[3];
  // Head.
  // A layer of two subsets (the eyes, the eyebrows) reads its texture
  // twice, once through each subset's coordinates: one feature each side.
  Binding layers[std::size(kHeadLayers)][2];
  Rgb layer_colours[std::size(kHeadLayers)];
  Rgb layer_colour_g;  // the base layer's green: colour 8
  Rgb skin;
};

struct Vertex {
  V3 p, n;
  float uv[14] = {};
  uint8_t bones[4] = {};
  float weights[4] = {};
  float ao = 1;
};

// The body's depth bias (see PrepareConsoleAvatar): about 1/80 of the
// figure's height, enough to keep it under a shirt it nearly touches and too
// little to hide an arm in front of the chest.
constexpr double kBodyDepthBias = 0.02;

struct Mesh {
  std::vector<Vertex> verts;
  std::vector<uint32_t> indices;
  Material material;
  bool prop = false;  // skinned to the prop's skeleton
  // How far behind its true depth the mesh is tested, in model units.
  double depth_bias = 0;
};

struct Bone {
  int parent = -1;
  V3 rest;
  // The manifest's height and weight as xam scales the stock skeleton
  // (0x81974E10): the height scales the root evenly (the whole figure, its
  // feet kept on the ground) and the head the other way; the weight widens
  // or narrows the bones of the belly, chest, neck and limbs, each only
  // around itself.
  V3 scale{1, 1, 1};
  // In the model's space (the stock skeleton has none; a prop's may).
  Mat3 rest_rotation;
};

// A key of an item's animation for one bone, local to the parent and on
// top of the rest pose.
struct Key {
  V3 position;
  Quat rotation;
};

}  // namespace

class ConsoleAvatarModel {
 public:
  std::vector<std::vector<Texture>> textures;  // per component
  std::vector<Mesh> meshes;
  std::vector<Bone> bones;
  // A prop with a skeleton of its own, and the animation it carries for
  // the avatar and itself (frames x bones keys).
  std::vector<Bone> prop_bones;
  uint32_t frames = 0;
  double fps = 15;
  std::vector<Key> body_keys, prop_keys;
  // Height of the figure arms down and the middle of it, for fitting.
  double top = 1.5, bottom = 0, half_width = 0.4;
};

namespace {

Rgb ToRgb(const std::array<float, 4>& c) {
  return {std::clamp(c[0], 0.0f, 1.0f), std::clamp(c[1], 0.0f, 1.0f),
          std::clamp(c[2], 0.0f, 1.0f)};
}

Material BuildMaterial(const HostAvatarMesh& mesh,
                       const std::vector<Texture>& textures) {
  Material mat;
  std::map<uint32_t, Rgb> colours;
  std::map<uint32_t, Binding> bindings;
  for (const auto& subset : mesh.subsets) {
    if (subset.type == 1) {
      Binding binding;
      if (subset.a < textures.size()) {
        binding.texture = &textures[subset.a];
      }
      binding.uv = subset.b < 7 ? subset.b : 0;
      bindings.emplace(subset.id, binding);
    } else {
      colours[subset.id] = ToRgb(subset.color);
    }
  }
  auto colour = [&](uint32_t id) {
    auto it = colours.find(id);
    return it != colours.end() ? it->second : Rgb{1, 1, 1};
  };
  auto binding = [&](uint32_t id) {
    auto it = bindings.find(id);
    return it != bindings.end() ? it->second : Binding{};
  };
  mat.skin = colours.count(0xD) ? colour(0xD) : colour(0x1B);
  for (uint32_t id = 5; id <= 0xC; ++id) {
    if (bindings.count(id)) {
      mat.head = true;
    }
  }
  if (mat.head) {
    for (size_t i = 0; i < std::size(kHeadLayers); ++i) {
      size_t n = 0;
      for (uint32_t id : kHeadLayers[i].subset_ids) {
        if (!id || !bindings.count(id)) {
          continue;
        }
        Binding b = binding(id);
        // The same texture through the same coordinates twice would only
        // darken its edges.
        if (n && b.texture == mat.layers[i][0].texture &&
            b.uv == mat.layers[i][0].uv) {
          continue;
        }
        // The features (the mouth, the eyes, the eyebrows, facial hair)
        // cover only their part of the head; the skin's layers all of it.
        b.border = kHeadLayers[i].kind == LayerKind::kTinted;
        mat.layers[i][n++] = b;
      }
      mat.layer_colours[i] = colour(kHeadLayers[i].colour_id);
    }
    mat.layer_colour_g = colour(0x15);
  } else {
    mat.diffuse = binding(1);
    mat.mask = binding(2);
    mat.decal = binding(3);
    for (int i = 0; i < 3; ++i) {
      mat.colours[i] = colour(0x16 + i);
    }
  }
  return mat;
}

Rgb Albedo(const Material& mat, const float* uv) {
  auto sample = [uv](const Binding& b) {
    return b.texture->Sample(uv[b.uv * 2], uv[b.uv * 2 + 1], b.border);
  };
  if (!mat.head) {
    Rgb colour{0.8f, 0.8f, 0.8f};
    if (mat.diffuse.valid()) {
      const Rgba d = sample(mat.diffuse);
      colour = {d.r, d.g, d.b};
    }
    if (mat.mask.valid()) {
      const Rgba m = sample(mat.mask);
      const Rgb tint =
          mat.colours[0] * m.r + mat.colours[1] * m.g + mat.colours[2] * m.b;
      colour = Lerp(colour, tint, m.a);
    }
    if (mat.decal.valid()) {
      const Rgba d = sample(mat.decal);
      colour = Lerp(colour, Rgb{d.r, d.g, d.b}, d.a);
    }
    return colour;
  }
  Rgb colour = mat.skin;
  for (size_t i = 0; i < std::size(kHeadLayers); ++i) {
    for (const Binding& layer : mat.layers[i]) {
      if (!layer.valid()) {
        continue;
      }
      const Rgba t = sample(layer);
      Rgb target;
      switch (kHeadLayers[i].kind) {
        case LayerKind::kBase:
          target = mat.layer_colours[i] * t.r + mat.layer_colour_g * t.g +
                   mat.skin * t.b;
          break;
        case LayerKind::kRedOnly:
          target = mat.layer_colours[i] * t.r;
          break;
        default:
          target = mat.layer_colours[i] * t.r + Rgb{t.g, t.g, t.g} +
                   mat.skin * t.b;
          break;
      }
      colour = Lerp(colour, target, t.a);
    }
  }
  return colour;
}

// The editor's light (pixel constants c0-c5, c100 and c101), in the view:
// x right, y up, z towards the viewer. The editor builds the avatar with
// the other handedness, so the directions' z is turned around here.
const V3 kKeyDir = Normalize(V3(0.5, 0.612, 0.612));
const Rgb kKeyColour{0.4f, 0.4f, 0.4f};
const V3 kWarmDir = Normalize(V3(0.342, 0.0, -0.94));
const Rgb kWarmColour{0.2f, 0.1f, 0.05f};
const V3 kCoolDir = V3(1.0, 0.0, 0.0);
const Rgb kCoolColour{0.1f, 0.1f, 0.2f};
const Rgb kAmbient{0.55f, 0.55f, 0.55f};
const Rgb kRimColour{0.902f, 0.737f, 0.557f};
constexpr double kRimPower = 1.0;
// The editor draws into a render target that is presented afterwards; what
// it does there (exposure, gamma) wasn't read. Taken as is, the light above
// adds up past 1 and the rim term washes the edges out, so both are toned
// down here until that pass is known.
constexpr float kExposure = 0.8f;
constexpr float kRimStrength = 0.25f;

// Bones the pose moves (the stock skeleton read out of xam 17559).
enum : int {
  kBoneSpine = 5,
  kBoneNeck = 14,
  kBoneHead = 19,
  kBoneShoulderL = 20,  // the figure's left, at +x
  kBoneShoulderR = 22,
  kBoneElbowL = 25,
  kBoneElbowR = 28,
};

struct Pose {
  double overall = 1;  // the root's even scale, about the ground
  std::vector<Mat3> rot;  // per bone, model space, the scale included
  std::vector<Mat3> turn;  // the same without the scale, for normals
  std::vector<V3> origin, moved;  // rest joint and where it went
  // The prop's bones, the same way.
  std::vector<Mat3> prop_rot;
  std::vector<V3> prop_origin, prop_moved;
};

Mat3 ScaleMat(const V3& s) {
  Mat3 m;
  m.m[0][0] = s.x;
  m.m[1][1] = s.y;
  m.m[2][2] = s.z;
  return m;
}

// Rotations per bone about its joint, applied down the hierarchy.
// The key of |bone| at |time| seconds into the looping animation, between
// the two frames around it.
Key KeyAt(const std::vector<Key>& keys, uint32_t frames, size_t bones,
          size_t bone, double fps, double time) {
  const double at = std::fmod(std::max(0.0, time) * fps, double(frames));
  const uint32_t f0 = std::min(uint32_t(at), frames - 1);
  const uint32_t f1 = (f0 + 1) % frames;
  const double t = at - f0;
  const Key& a = keys[size_t(f0) * bones + bone];
  const Key& b = keys[size_t(f1) * bones + bone];
  return {a.position + (b.position - a.position) * t,
          Nlerp(a.rotation, b.rotation, t)};
}

Pose PoseAt(const ConsoleAvatarModel& model, double t, double wave) {
  const size_t n = model.bones.size();
  std::vector<Mat3> local(n);
  std::vector<V3> shift(n);
  const bool animated = model.frames && model.body_keys.size() ==
                                            size_t(model.frames) * n;
  auto set = [&](int bone, const Mat3& m) {
    if (bone >= 0 && size_t(bone) < n) {
      local[bone] = m;
    }
  };
  if (animated) {
    // The item's animation: every bone's rotation, and the root's move.
    for (size_t b = 0; b < n; ++b) {
      const Key key = KeyAt(model.body_keys, model.frames, n, b, model.fps, t);
      local[b] = QuatToMat(key.rotation);
      shift[b] = key.position;
    }
    wave = 0;
  }
  const double breathe = animated ? 0 : std::sin(t * 2.0);
  const double sway = std::sin(t * 0.7);
  const V3 x(1, 0, 0), y(0, 1, 0), z(0, 0, 1);
  if (!animated) {
    set(kBoneSpine, AxisAngle(x, 0.01 * breathe) * AxisAngle(z, 0.015 * sway));
    set(kBoneHead, AxisAngle(y, 0.2 * std::sin(t * 0.45)) *
                       AxisAngle(x, 0.05 * std::sin(t * 0.9 + 1)));
    // Arms down from the T pose, elbows a little bent and the hands forward.
    const double arm = 1.25 + 0.03 * std::sin(t * 1.1);
    set(kBoneShoulderL, AxisAngle(z, -arm) * AxisAngle(y, -0.12));
    set(kBoneElbowL, AxisAngle(y, -0.25));
    // The wave: the upper arm out to the side a little below the shoulder,
    // the forearm bent up from the elbow and swinging side to side. The right
    // arm lies along -x in the T pose, so a positive turn about z lowers it
    // and a negative one raises it. The forearm also turns about its length
    // so the palm, facing down in the T pose, faces the viewer.
    const double wave_t = std::clamp(wave, 0.0, 1.0);
    const double right_arm = arm + (0.2 - arm) * wave_t;
    set(kBoneShoulderR, AxisAngle(z, right_arm) * AxisAngle(y, 0.12));
    set(kBoneElbowR,
        AxisAngle(y, 0.25 * (1 - wave_t)) *
            AxisAngle(z, -wave_t * (1.6 + 0.3 * std::sin(t * 8.0))) *
            AxisAngle(x, -1.5 * wave_t));
  }

  Pose pose;
  pose.rot.resize(n);
  pose.turn.resize(n);
  pose.origin.resize(n);
  pose.moved.resize(n);
  for (size_t b = 0; b < n; ++b) {
    const Bone& bone = model.bones[b];
    pose.origin[b] = bone.rest;
    if (bone.parent < 0 || size_t(bone.parent) >= b) {
      pose.turn[b] = local[b];
      pose.moved[b] = bone.rest + shift[b];
    } else {
      const int p = bone.parent;
      // The joint follows the parent; the bone turns about it.
      pose.moved[b] = pose.moved[p] +
                      pose.turn[p] * (bone.rest - pose.origin[p] + shift[b]);
      pose.turn[b] = pose.turn[p] * local[b];
    }
    pose.rot[b] =
        b == 0 ? pose.turn[b] : pose.turn[b] * ScaleMat(bone.scale);
  }
  if (n) {
    pose.overall = std::clamp(model.bones[0].scale.y, 0.5, 1.5);
  }
  // The prop: each bone turns by its key after its rest rotation relative
  // to the parent, and moves by the key's position on top of its rest
  // offset; the root's is in the avatar's space.
  const size_t pn = model.prop_bones.size();
  const bool prop_animated =
      model.frames && model.prop_keys.size() == size_t(model.frames) * pn;
  pose.prop_rot.resize(pn);
  pose.prop_origin.resize(pn);
  pose.prop_moved.resize(pn);
  std::vector<Mat3> world(pn);
  for (size_t b = 0; b < pn; ++b) {
    const Bone& bone = model.prop_bones[b];
    Key key;
    if (prop_animated) {
      key = KeyAt(model.prop_keys, model.frames, pn, b, model.fps, t);
    }
    const Mat3 turn = QuatToMat(key.rotation);
    if (bone.parent < 0 || size_t(bone.parent) >= b) {
      world[b] = bone.rest_rotation * turn;
      pose.prop_moved[b] = bone.rest + key.position;
    } else {
      const Bone& parent = model.prop_bones[bone.parent];
      const Mat3 to_parent = Transpose(parent.rest_rotation);
      world[b] = world[bone.parent] * (to_parent * bone.rest_rotation) * turn;
      pose.prop_moved[b] =
          pose.prop_moved[bone.parent] +
          world[bone.parent] *
              (to_parent * (bone.rest - parent.rest) + key.position);
    }
    pose.prop_rot[b] = world[b] * Transpose(bone.rest_rotation);
    pose.prop_origin[b] = bone.rest;
  }
  return pose;
}

// A vertex moved by its bones: the avatar's, or the prop's for its meshes.
void SkinVertex(const ConsoleAvatarModel& model, const Pose& pose,
                const Mesh& mesh, const Vertex& v, V3* p_out, V3* n_out) {
  V3 p, n;
  for (int j = 0; j < 4; ++j) {
    if (v.weights[j] <= 0) {
      continue;
    }
    if (mesh.prop) {
      if (pose.prop_rot.empty()) {
        p = p + v.p * v.weights[j];
        n = n + v.n * v.weights[j];
        continue;
      }
      const size_t b = std::min<size_t>(v.bones[j], pose.prop_rot.size() - 1);
      p = p + (pose.prop_moved[b] +
               pose.prop_rot[b] * (v.p - pose.prop_origin[b])) *
                  v.weights[j];
      n = n + (pose.prop_rot[b] * v.n) * v.weights[j];
      continue;
    }
    const size_t b = std::min<size_t>(v.bones[j], pose.rot.size() - 1);
    p = p + (pose.moved[b] + pose.rot[b] * (v.p - pose.origin[b])) *
                v.weights[j];
    const V3& sc = model.bones[b].scale;
    n = n + (pose.turn[b] * V3(v.n.x / sc.x, v.n.y / sc.y, v.n.z / sc.z)) *
                v.weights[j];
  }
  *p_out = p;
  *n_out = n;
}

constexpr int kSuperSample = 2;
constexpr double kCameraDistance = 6.0;

AvatarImage Render(const ConsoleAvatarModel& model, int out_w, int out_h,
               double time, double yaw, double wave,
               const ConsoleAvatarCamera& camera, double* scale_out,
               double* ground_out) {
  const int w = out_w * kSuperSample;
  const int h = out_h * kSuperSample;
  // The same scale for every avatar, for the tallest one the sliders make,
  // so a taller avatar stands taller; feet on the ground line.
  constexpr double kRoom = 1.62;
  const double height = std::max(kRoom, model.top - model.bottom);
  const double zoom = std::clamp(camera.zoom, 1.0, 6.0);
  const double k =
      std::min(h * 0.96 / (height * 1.04), w * 0.96 / 0.9) * zoom;
  // Closer in, the view slides from the middle of the room to the focus.
  const double room_centre = model.bottom + height * 1.04 / 2;
  const double focus_y =
      model.bottom +
      std::clamp(camera.focus, 0.0, 1.0) * (model.top - model.bottom);
  const double centre_y =
      room_centre + (focus_y - room_centre) * (1.0 - 1.0 / zoom);
  *scale_out = k / kSuperSample;
  *ground_out = h * 0.5 + (centre_y - model.bottom) * k;
  const Pose pose = PoseAt(model, time, wave);
  const Mat3 turn = AxisAngle(V3(0, 1, 0), yaw);

  struct Screen {
    double x, y, z;
    V3 n;
  };
  struct Tri {
    uint32_t mesh, a, b, c;
  };
  std::vector<std::vector<Screen>> screens(model.meshes.size());
  std::vector<Tri> tris;
  for (size_t m = 0; m < model.meshes.size(); ++m) {
    const Mesh& mesh = model.meshes[m];
    auto& sv = screens[m];
    sv.resize(mesh.verts.size());
    for (size_t i = 0; i < mesh.verts.size(); ++i) {
      const Vertex& v = mesh.verts[i];
      V3 p, n;
      SkinVertex(model, pose, mesh, v, &p, &n);
      p = turn * (p * pose.overall);
      n = Normalize(turn * n);
      const double persp = kCameraDistance / (kCameraDistance - p.z);
      sv[i] = {w * 0.5 + p.x * k * persp,
               h * 0.5 - (p.y - centre_y) * k * persp,
               p.z - mesh.depth_bias, n};
    }
    for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      // Only triangles of the mesh's own vertices.
      if (mesh.indices[i] >= sv.size() || mesh.indices[i + 1] >= sv.size() ||
          mesh.indices[i + 2] >= sv.size()) {
        continue;
      }
      tris.push_back({uint32_t(m), mesh.indices[i], mesh.indices[i + 1],
                      mesh.indices[i + 2]});
    }
  }

  std::vector<float> depth(size_t(w) * h, -1e9f);
  std::vector<int32_t> owner(size_t(w) * h, -1);
  std::vector<float> bary(size_t(w) * h * 2);
  std::vector<Rgb> colour(size_t(w) * h);
  auto band = [&](int band_y0, int band_y1) {
    for (size_t t = 0; t < tris.size(); ++t) {
      const auto& sv = screens[tris[t].mesh];
      const Screen& a = sv[tris[t].a];
      const Screen& b = sv[tris[t].b];
      const Screen& c = sv[tris[t].c];
      if (a.n.z < -0.35 && b.n.z < -0.35 && c.n.z < -0.35) {
        continue;
      }
      const double area =
          (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
      if (std::abs(area) < 1e-9) {
        continue;
      }
      const int x0 = std::max(0, int(std::floor(std::min({a.x, b.x, c.x}))));
      const int x1 =
          std::min(w - 1, int(std::ceil(std::max({a.x, b.x, c.x}))));
      const int y0 =
          std::max(band_y0, int(std::floor(std::min({a.y, b.y, c.y}))));
      const int y1 =
          std::min(band_y1 - 1, int(std::ceil(std::max({a.y, b.y, c.y}))));
      if (x0 > x1 || y0 > y1) {
        continue;
      }
      const double inv = 1.0 / area;
      const double d0 = (b.y - c.y) * inv;
      const double d1 = (c.y - a.y) * inv;
      for (int y = y0; y <= y1; ++y) {
        const double py = y + 0.5;
        const double px = x0 + 0.5;
        double w0 = ((b.x - px) * (c.y - py) - (b.y - py) * (c.x - px)) * inv;
        double w1 = ((c.x - px) * (a.y - py) - (c.y - py) * (a.x - px)) * inv;
        for (int x = x0; x <= x1; ++x, w0 += d0, w1 += d1) {
          const double w2 = 1.0 - w0 - w1;
          if (w0 < 0 || w1 < 0 || w2 < 0) {
            continue;
          }
          const double z = a.z * w0 + b.z * w1 + c.z * w2;
          const size_t idx = size_t(y) * w + x;
          if (z <= depth[idx]) {
            continue;
          }
          depth[idx] = float(z);
          owner[idx] = int32_t(t);
          bary[idx * 2] = float(w0);
          bary[idx * 2 + 1] = float(w1);
        }
      }
    }
    for (size_t idx = size_t(band_y0) * w; idx < size_t(band_y1) * w; ++idx) {
      const int32_t t = owner[idx];
      if (t < 0) {
        continue;
      }
      const Tri& tri = tris[t];
      const Mesh& mesh = model.meshes[tri.mesh];
      const auto& sv = screens[tri.mesh];
      const float w0 = bary[idx * 2], w1 = bary[idx * 2 + 1];
      const float w2 = 1 - w0 - w1;
      const Vertex& va = mesh.verts[tri.a];
      const Vertex& vb = mesh.verts[tri.b];
      const Vertex& vc = mesh.verts[tri.c];
      float uv[14];
      for (int i = 0; i < 14; ++i) {
        uv[i] = va.uv[i] * w0 + vb.uv[i] * w1 + vc.uv[i] * w2;
      }
      const V3 n = Normalize(sv[tri.a].n * w0 + sv[tri.b].n * w1 +
                             sv[tri.c].n * w2);
      const float ao = va.ao * w0 + vb.ao * w1 + vc.ao * w2;
      const Rgb albedo = Albedo(mesh.material, uv) * ao;
      auto lit = [&n](const V3& dir, const Rgb& c) {
        return c * float(std::clamp(Dot(n, dir), 0.0, 1.0));
      };
      const Rgb light = kAmbient + lit(kKeyDir, kKeyColour) +
                        lit(kWarmDir, kWarmColour) +
                        lit(kCoolDir, kCoolColour);
      const double facing = std::clamp(n.z, 0.0, 1.0);
      const float rim = float(std::pow(1.0 - facing, kRimPower));
      colour[idx] = (albedo * light + kRimColour * (rim * kRimStrength)) *
                    kExposure;
    }
  };
  const int bands =
      std::clamp(int(std::thread::hardware_concurrency()), 1, 8);
  std::vector<std::thread> workers;
  for (int i = 1; i < bands; ++i) {
    workers.emplace_back(band, h * i / bands, h * (i + 1) / bands);
  }
  band(0, h / bands);
  for (auto& worker : workers) {
    worker.join();
  }

  AvatarImage image;
  image.width = out_w;
  image.height = out_h;
  image.rgba.assign(size_t(out_w) * out_h * 4, 0);
  unsigned char* px = image.rgba.data();
  for (int y = 0; y < out_h; ++y) {
    for (int x = 0; x < out_w; ++x) {
      Rgb sum;
      int covered = 0;
      for (int j = 0; j < kSuperSample; ++j) {
        for (int i = 0; i < kSuperSample; ++i) {
          const size_t idx =
              size_t(y * kSuperSample + j) * w + (x * kSuperSample + i);
          if (owner[idx] >= 0) {
            sum = sum + colour[idx];
            ++covered;
          }
        }
      }
      const size_t o = size_t(y) * out_w + x;
      auto channel = [covered](float v) {
        return (unsigned char)(std::clamp(v / covered, 0.0f, 1.0f) * 255);
      };
      if (covered) {
        px[o * 4 + 0] = channel(sum.r);
        px[o * 4 + 1] = channel(sum.g);
        px[o * 4 + 2] = channel(sum.b);
      }
      px[o * 4 + 3] =
          (unsigned char)(covered * 255 / (kSuperSample * kSuperSample));
    }
  }
  return image;
}

}  // namespace

std::shared_ptr<const ConsoleAvatarModel> PrepareConsoleAvatar(
    const HostAvatar& avatar) {
  auto model = std::make_shared<ConsoleAvatarModel>();
  for (const auto& component : avatar.components) {
    std::vector<Texture> textures;
    for (const auto& t : component.textures) {
      Texture texture;
      if (!t.rgba.empty()) {
        texture.w = int(t.width);
        texture.h = int(t.height);
        texture.rgba = t.rgba;
      }
      textures.push_back(std::move(texture));
    }
    model->textures.push_back(std::move(textures));
  }
  for (const auto& b : avatar.bones) {
    Bone bone;
    bone.parent = b.parent < avatar.bones.size() ? int(b.parent) : -1;
    bone.rest =
        V3(b.rest_position[0], b.rest_position[1], b.rest_position[2]);
    bone.scale = V3(b.scale[0], b.scale[1], b.scale[2]);
    model->bones.push_back(bone);
  }
  if (model->bones.empty()) {
    model->bones.push_back({});
  }
  for (const HostAvatarBone& b : avatar.prop_bones) {
    Bone bone;
    bone.parent = b.parent < avatar.prop_bones.size() ? int(b.parent) : -1;
    bone.rest =
        V3(b.rest_position[0], b.rest_position[1], b.rest_position[2]);
    bone.rest_rotation = QuatToMat({b.rest_rotation[0], b.rest_rotation[1],
                                    b.rest_rotation[2], b.rest_rotation[3]});
    model->prop_bones.push_back(bone);
  }
  const auto& animation = avatar.animation;
  if (animation.frames && animation.body_bones == model->bones.size() &&
      animation.prop_bones == model->prop_bones.size()) {
    auto keys = [](const std::vector<kernel::xam::avatar::HostAnimationKey>&
                       in,
                   std::vector<Key>* out) {
      out->reserve(in.size());
      for (const auto& k : in) {
        out->push_back({V3(k.position[0], k.position[1], k.position[2]),
                        {k.rotation[0], k.rotation[1], k.rotation[2],
                         k.rotation[3]}});
      }
    };
    keys(animation.body, &model->body_keys);
    keys(animation.prop, &model->prop_keys);
    model->frames = animation.frames;
    model->fps = animation.fps;
  }
  double top = -1e9, bottom = 1e9;
  for (const auto& m : avatar.meshes) {
    if (m.component >= model->textures.size()) {
      continue;
    }
    Mesh mesh;
    mesh.material = BuildMaterial(m, model->textures[m.component]);
    mesh.prop = avatar.components[m.component].mask == 0x1000;
    // The body (component 0x0002) runs whole under the clothes, a hair's
    // breadth below them, and pokes through where the two nearly touch
    // (the chest and shoulders under a shirt). Tested a little further
    // back, it only shows where nothing is worn over it.
    if (avatar.components[m.component].mask == 0x0002) {
      mesh.depth_bias = kBodyDepthBias;
    }
    mesh.verts.resize(m.positions.size());
    for (size_t i = 0; i < m.positions.size(); ++i) {
      Vertex& v = mesh.verts[i];
      v.p = V3(m.positions[i][0], m.positions[i][1], m.positions[i][2]);
      v.n = V3(m.normals[i][0], m.normals[i][1], m.normals[i][2]);
      std::copy(m.uvs[i].begin(), m.uvs[i].end(), v.uv);
      // +0x10: four weights, a byte each; +0x14: the bones they go with;
      // +0x18: a D3DCOLOR whose grey is the ambient occlusion.
      float total = 0;
      for (int j = 0; j < 4; ++j) {
        v.weights[j] = float((m.packed[i][0] >> (24 - 8 * j)) & 0xFF);
        v.bones[j] = uint8_t((m.packed[i][1] >> (24 - 8 * j)) & 0xFF);
        total += v.weights[j];
      }
      if (total <= 0) {
        v.weights[3] = 1;
        v.bones[3] = 0;
        total = 1;
      }
      for (float& weight : v.weights) {
        weight /= total;
      }
      v.ao = float((m.packed[i][2] >> 8) & 0xFF) / 255.0f;
      top = std::max(top, v.p.y);
      bottom = std::min(bottom, v.p.y);
    }
    mesh.indices.assign(m.indices.begin(), m.indices.end());
    model->meshes.push_back(std::move(mesh));
  }
  if (model->meshes.empty()) {
    return nullptr;
  }
  // The fit is for the posed figure: height and weight change its size,
  // and an animation (with its prop) may reach higher.
  const int samples = model->frames ? 24 : 1;
  for (int sample = 0; sample < samples; ++sample) {
    const Pose pose =
        PoseAt(*model, sample * model->frames / model->fps / samples, 0);
    for (const Mesh& mesh : model->meshes) {
      for (const Vertex& v : mesh.verts) {
        V3 p, n;
        SkinVertex(*model, pose, mesh, v, &p, &n);
        top = std::max(top, p.y * pose.overall);
        bottom = std::min(bottom, p.y * pose.overall);
      }
    }
  }
  model->top = top;
  model->bottom = bottom;
  model->half_width = std::max(0.3, (top - bottom) * 0.25);
  return model;
}

double ConsoleAvatarHeight(const ConsoleAvatarModel& model) {
  return model.top - model.bottom;
}

AvatarImage RenderConsoleAvatar(const ConsoleAvatarModel& model, int width,
                            int height, double time, double yaw, double wave,
                            double* ground_y, double* scale) {
  return RenderConsoleAvatar(model, width, height, time, yaw, wave,
                             ConsoleAvatarCamera(), ground_y, scale);
}

AvatarImage RenderConsoleAvatar(const ConsoleAvatarModel& model, int width,
                            int height, double time, double yaw, double wave,
                            const ConsoleAvatarCamera& camera,
                            double* ground_y, double* scale) {
  double s = 1, g = 0;
  AvatarImage image = Render(model, std::max(4, width), std::max(4, height), time,
                         yaw, wave, camera, &s, &g);
  if (ground_y) {
    *ground_y = g / kSuperSample;
  }
  if (scale) {
    *scale = s;
  }
  return image;
}

}  // namespace ui
}  // namespace xe

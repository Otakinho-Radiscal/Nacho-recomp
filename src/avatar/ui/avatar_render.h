/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2026 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * nacho-recomp: from Kixenia's src/xenia/ui/console_avatar_wx.h, without wx.
 */

#ifndef DCC_AVATAR_UI_AVATAR_RENDER_H_
#define DCC_AVATAR_UI_AVATAR_RENDER_H_

#include <memory>

#include <cstdint>
#include <vector>

#include "../xam_avatar_assets.h"

namespace xe {
namespace ui {

// The profile's console avatar, as the dashboard's avatar editor
// (AvatarEditor.xex in system update 17559) draws it. The parts, textures,
// colours and skeleton come from the emulated xam (avatar::BuildHostAvatar,
// out of the user's own AvatarAssetPack); this side only shades and poses
// them, following the editor's pixel shaders and the light it sets:
//
// - clothes and body (shader C45069093C5A1275): the diffuse map, blended
//   towards R * colour 0x16 + G * 0x17 + B * 0x18 by the colour mask's
//   alpha, then the decal over it by its alpha;
// - the head (shader FB79EB740C314B1F): six layers, each blended over the
//   last by its alpha towards R * its colour + G + B * skin (the base layer
//   uses colours 7 and 8 for R and G, the eye shadow layer only R);
// - times the vertex's ambient occlusion, then lit by an ambient term and
//   three directional lights, plus a rim term.
class ConsoleAvatarModel;

// A rendered avatar: |width| x |height| pixels, RGBA with straight alpha.
struct AvatarImage {
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;
};

std::shared_ptr<const ConsoleAvatarModel> PrepareConsoleAvatar(
    const kernel::xam::avatar::HostAvatar& avatar);

// The avatar rendered at |width| x |height| with alpha, and where its feet
// are: |ground_y| from the top, and |scale| pixels per metre.
AvatarImage RenderConsoleAvatar(const ConsoleAvatarModel& model, int width,
                            int height, double time, double yaw, double wave,
                            double* ground_y, double* scale);

// Where the camera looks: |zoom| 1 frames the whole figure and more comes
// closer (up to 6); |focus| is the height it closes in on, a fraction of the
// figure from the soles (0) to the top of the head (1).
struct ConsoleAvatarCamera {
  double zoom = 1.0;
  double focus = 0.5;
};
AvatarImage RenderConsoleAvatar(const ConsoleAvatarModel& model, int width,
                            int height, double time, double yaw, double wave,
                            const ConsoleAvatarCamera& camera,
                            double* ground_y, double* scale);

// How tall the figure stands, soles to the top of the head, in metres.
double ConsoleAvatarHeight(const ConsoleAvatarModel& model);

}  // namespace ui
}  // namespace xe

#endif  // DCC_AVATAR_UI_AVATAR_RENDER_H_

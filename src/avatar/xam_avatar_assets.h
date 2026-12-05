/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2025 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 */

#ifndef XENIA_KERNEL_XAM_XAM_AVATAR_ASSETS_H_
#define XENIA_KERNEL_XAM_XAM_AVATAR_ASSETS_H_

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <span>
#include <string>
#include <vector>

#include "xe_compat.h"

namespace xe {
namespace kernel {
namespace xam {
namespace avatar {

constexpr uint32_t kManifestSize = 0x3E8;

// What the title passed to XamAvatarInitialize that changes how assets are
// built: the skinning version it expects and its coordinate system.
void SetInitializeParameters(uint32_t version, uint32_t coordinate_mode);

// The body type of a manifest: 1 for the stock male body, 2 for the stock
// female one, 0 for anything else.
uint32_t ManifestBodyType(const uint8_t* manifest);

// A part of the AvatarAssetPack the running title ships.
struct CatalogEntry {
  uint16_t index;      // Position in AvatarAssetPack.toc, the stock ID's index.
  uint32_t mask;       // Components it covers (or face texture/shape slot).
  // Byte 4 of the entry, as stock ids carry it: the bodies the part fits,
  // 1 male, 2 female, 3 both.
  uint8_t body_type;
  // Byte 5: whom the part is styled for, the same bits; 0 for extras made
  // for anyone (every face feature and hair fits both bodies, but most are
  // meant for one).
  uint8_t style;
  // Byte 6 of the entry: bit 0 lists it in the avatar editor, bit 1 hides
  // it (the filter EnumerateAssets applies).
  uint8_t listing;
  // The id at +0x9C of the entry: for eyes, the eye shadow made for them.
  std::array<uint8_t, 16> link_id;
  std::string name;
};
// The parts with data, named in the language (an XC_LANGUAGE value, English
// when out of range). Empty when the title has no AvatarAssetPack.
std::vector<CatalogEntry> AssetCatalog(uint32_t language);

// The color trios the stock part at |index| offers for its three tints
// (from its asset, in the AvatarAssetPack), ARGB; empty when it has none.
std::vector<std::array<uint32_t, 3>> PartColorChoices(uint16_t index);

// The 16-byte ID of a stock part: {mask, index, body type} and the stock GUID.
void MakeStockId(uint8_t* id, uint32_t mask, uint16_t index,
                 uint16_t body_type);

// XamAvatarBeginEnumAssets, EnumAssets and EndEnumAssets, which walk the
// AvatarAssetPack through the TOC reader (0x8197C398, 0x8197CE48,
// 0x8197C420). The filter keeps the parts whose mask and body type share a
// bit with the given ones (flags 4 and 8: equal them), listed in the editor
// unless flag 2 asks for the hidden ones too; flag 1 fills the name in the
// language and flag 0x10 matches the second body byte of the entry. Each
// item is 0x2C4 bytes (0x8197E300): the stock ID, the entry, the name
// (UTF-16BE, up to 63 characters) and the pack's bit.
constexpr uint32_t kAssetItemSize = 0x2C4;
void BeginAssetEnumeration(uint32_t mask, uint8_t body_type, uint32_t flags,
                           uint32_t language);
// Writes up to count items to out and returns how many; 0 once the pack is
// walked, without an enumeration, or for a title initialized with a version
// below 4, as xam answers (0x8196B6C0).
uint32_t EnumerateAssets(uint8_t* out, uint32_t count);
void EndAssetEnumeration();

// Fills count manifests with random avatars of the allowed body types (1
// male, 2 female, 3 either), as xam's generator does. False without an
// AvatarAssetPack.
bool RandomManifests(uint8_t* out, uint32_t count, uint32_t body_types);

// WearNow's handler (xam 17559 0x81982890) once it has the manifest: puts the
// asset |id| on it. 0 and |*changed| false when the asset isn't made for the
// manifest's body (nothing is done); 0x80070057 for a mask outside 0x1FFC
// (textures and shapes aren't worn); else 0x8196D1B0's result, and the manifest
// is changed only when that is 0.
X_HRESULT WearPart(uint8_t* manifest, const uint8_t* id, bool* changed);

// XamAvatarGetAssetBinary: the STRB of an installed avatar item (see
// util/avatar_asset_binary.h) into the title's buffer. |capacity_address| is
// the guest word that holds the buffer's size going in and the asset's coming
// out. An HRESULT: 0, or what the xam gives (0x8007000E when the buffer is too
// small, 0x80004005 when the asset is not there or is not installed).
X_HRESULT GetAssetBinary(const uint8_t* id, uint32_t flags,
                         uint32_t capacity_address, uint32_t buffer_address);

// Appends a part record for the asset |id| to a manifest, so GetAssets looks
// the asset up: the record is the id, the component mask (the low 16 bits of
// the id's first word) and no colors. False when the manifest has no room.
// Only for the avatar_debug_wear_item developer option.
bool AddPartToManifest(uint8_t* manifest, const uint8_t* id);

// Sizes of the two buffers XamAvatarGetAssets fills for a component mask.
void GetAssetsResultSize(uint16_t component_mask, uint32_t* result_size,
                         uint32_t* gpu_resource_size);

// Adds a title supplied asset to the manifest in guest memory, as xam's
// avatar app does.
X_HRESULT SetCustomAsset(uint32_t buffer_size, uint32_t asset_data_ptr,
                         uint32_t custom_color_count,
                         uint32_t custom_colors_ptr, uint32_t slot_enabled,
                         uint32_t manifest_ptr);

// Reads an animation into the title's animation (0x5990 bytes, its data
// where +0x598C points, with room for +0x5988 bytes), as xam does.
X_HRESULT LoadAnimation(const uint8_t* id, uint32_t output_ptr);

// Builds the components of the manifest into the title's buffers.
X_HRESULT GetAssets(const uint8_t* manifest, uint16_t component_mask,
                    uint32_t flags, uint32_t result_buffer_ptr,
                    uint32_t gpu_resource_buffer_ptr);

}  // namespace avatar
}  // namespace xam
}  // namespace kernel
}  // namespace xe

#endif  // XENIA_KERNEL_XAM_XAM_AVATAR_ASSETS_H_

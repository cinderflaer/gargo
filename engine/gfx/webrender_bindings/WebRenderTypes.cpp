/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WebRenderTypes.h"

#include "mozilla/ipc/ByteBuf.h"
#include "nsStyleConsts.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace wr {

WindowId NewWindowId() {
  static uint64_t sNextId = 1;

  WindowId id;
#ifdef MOZ_FIREBLOOD_GECKO
  id.mHandle = sNextId;
  sNextId = fb_gfx_wrtp_next_window_id(sNextId);
#else
  id.mHandle = sNextId++;
#endif
  return id;
}

BorderStyle ToBorderStyle(StyleBorderStyle aStyle) {
#ifdef MOZ_FIREBLOOD_GECKO
  switch (fb_gfx_wrtp_border_style_code(
      static_cast<int32_t>(aStyle),
      static_cast<int32_t>(StyleBorderStyle::None),
      static_cast<int32_t>(StyleBorderStyle::Solid),
      static_cast<int32_t>(StyleBorderStyle::Double),
      static_cast<int32_t>(StyleBorderStyle::Dotted),
      static_cast<int32_t>(StyleBorderStyle::Dashed),
      static_cast<int32_t>(StyleBorderStyle::Hidden),
      static_cast<int32_t>(StyleBorderStyle::Groove),
      static_cast<int32_t>(StyleBorderStyle::Ridge),
      static_cast<int32_t>(StyleBorderStyle::Inset),
      static_cast<int32_t>(StyleBorderStyle::Outset))) {
    case 0:
      return wr::BorderStyle::None;
    case 1:
      return wr::BorderStyle::Solid;
    case 2:
      return wr::BorderStyle::Double;
    case 3:
      return wr::BorderStyle::Dotted;
    case 4:
      return wr::BorderStyle::Dashed;
    case 5:
      return wr::BorderStyle::Hidden;
    case 6:
      return wr::BorderStyle::Groove;
    case 7:
      return wr::BorderStyle::Ridge;
    case 8:
      return wr::BorderStyle::Inset;
    case 9:
      return wr::BorderStyle::Outset;
    default:
      return wr::BorderStyle::None;
  }
#else
  switch (aStyle) {
    case StyleBorderStyle::None:
      return wr::BorderStyle::None;
    case StyleBorderStyle::Solid:
      return wr::BorderStyle::Solid;
    case StyleBorderStyle::Double:
      return wr::BorderStyle::Double;
    case StyleBorderStyle::Dotted:
      return wr::BorderStyle::Dotted;
    case StyleBorderStyle::Dashed:
      return wr::BorderStyle::Dashed;
    case StyleBorderStyle::Hidden:
      return wr::BorderStyle::Hidden;
    case StyleBorderStyle::Groove:
      return wr::BorderStyle::Groove;
    case StyleBorderStyle::Ridge:
      return wr::BorderStyle::Ridge;
    case StyleBorderStyle::Inset:
      return wr::BorderStyle::Inset;
    case StyleBorderStyle::Outset:
      return wr::BorderStyle::Outset;
  }
  return wr::BorderStyle::None;
#endif
}

wr::RepeatMode ToRepeatMode(StyleBorderImageRepeatKeyword aRepeat) {
#ifdef MOZ_FIREBLOOD_GECKO
  switch (fb_gfx_wrtp_repeat_mode_code(
      static_cast<int32_t>(aRepeat),
      static_cast<int32_t>(StyleBorderImageRepeatKeyword::Stretch),
      static_cast<int32_t>(StyleBorderImageRepeatKeyword::Repeat),
      static_cast<int32_t>(StyleBorderImageRepeatKeyword::Round),
      static_cast<int32_t>(StyleBorderImageRepeatKeyword::Space))) {
    case 0:
      return wr::RepeatMode::Stretch;
    case 1:
      return wr::RepeatMode::Repeat;
    case 2:
      return wr::RepeatMode::Round;
    case 3:
      return wr::RepeatMode::Space;
    default:
      MOZ_ASSERT(false);
      return wr::RepeatMode::Stretch;
  }
#else
  switch (aRepeat) {
    case StyleBorderImageRepeatKeyword::Stretch:
      return wr::RepeatMode::Stretch;
    case StyleBorderImageRepeatKeyword::Repeat:
      return wr::RepeatMode::Repeat;
    case StyleBorderImageRepeatKeyword::Round:
      return wr::RepeatMode::Round;
    case StyleBorderImageRepeatKeyword::Space:
      return wr::RepeatMode::Space;
    default:
      MOZ_ASSERT(false);
  }

  return wr::RepeatMode::Stretch;
#endif
}

ImageRendering ToImageRendering(StyleImageRendering aImageRendering) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_gfx_wrtp_image_rendering_pixelated(
             static_cast<int32_t>(aImageRendering),
             static_cast<int32_t>(StyleImageRendering::CrispEdges),
             static_cast<int32_t>(StyleImageRendering::Optimizespeed),
             static_cast<int32_t>(StyleImageRendering::Pixelated))
             ? wr::ImageRendering::Pixelated
             : wr::ImageRendering::Auto;
#else
  switch (aImageRendering) {
    case StyleImageRendering::Auto:
    case StyleImageRendering::Smooth:
    case StyleImageRendering::Optimizequality:
      return wr::ImageRendering::Auto;
    case StyleImageRendering::CrispEdges:
      // FIXME(bug 1728831): Historically we've returned Pixelated here, but
      // this should arguably pass CrispEdges to WebRender?
      // return wr::ImageRendering::CrispEdges;
      [[fallthrough]];
    case StyleImageRendering::Optimizespeed:
    case StyleImageRendering::Pixelated:
      return wr::ImageRendering::Pixelated;
  }
  return wr::ImageRendering::Auto;
#endif
}

void Assign_WrVecU8(wr::WrVecU8& aVec, mozilla::ipc::ByteBuf&& aOther) {
  aVec.data = aOther.mData;
  aVec.length = aOther.mLen;
  aVec.capacity = aOther.mCapacity;
  aOther.mData = nullptr;
  aOther.mLen = 0;
  aOther.mCapacity = 0;
}

WrSpatialId RootScrollNode() { return wr_root_scroll_node_id(); }

WrSpaceAndClipChain RootScrollNodeWithChain() {
  WrSpaceAndClipChain sacc;
  sacc.clip_chain = wr::ROOT_CLIP_CHAIN;
  sacc.space = wr_root_scroll_node_id();
  return sacc;
}

WrSpaceAndClipChain InvalidScrollNodeWithChain() {
  WrSpaceAndClipChain sacc;
  sacc.clip_chain = std::numeric_limits<uint64_t>::max();
  sacc.space = wr_root_scroll_node_id();
  return sacc;
}

}  // namespace wr
}  // namespace mozilla

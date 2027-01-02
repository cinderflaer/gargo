/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FlacDecoder.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include "MediaContainerType.h"
#include "mozilla/StaticPrefs_media.h"

namespace mozilla {

/* static */
bool FlacDecoder::IsEnabled() { return StaticPrefs::media_flac_enabled(); }

/* static */
bool FlacDecoder::IsSupportedType(const MediaContainerType& aContainerType) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!IsEnabled()) {
    return false;
  }
  {
    const auto& s = aContainerType.Type().AsString();
    const int32_t fbRc = fb_dom_flac_is_mime_u8(
        reinterpret_cast<const uint8_t*>(s.BeginReading()),
        static_cast<uint64_t>(s.Length()));
    if (fbRc == 0 || fbRc == 1) {
      return fbRc == 1;
    }
  }
#endif
  return IsEnabled() &&
         (aContainerType.Type() == MEDIAMIMETYPE("audio/flac") ||
          aContainerType.Type() == MEDIAMIMETYPE("audio/x-flac") ||
          aContainerType.Type() == MEDIAMIMETYPE("application/x-flac"));
}

/* static */
nsTArray<UniquePtr<TrackInfo>> FlacDecoder::GetTracksInfo(
    const MediaContainerType& aType) {
  nsTArray<UniquePtr<TrackInfo>> tracks;
  if (!IsSupportedType(aType)) {
    return tracks;
  }

  tracks.AppendElement(
      CreateTrackInfoWithMIMETypeAndContainerTypeExtraParameters(
          "audio/flac"_ns, aType));

  return tracks;
}

}  // namespace mozilla

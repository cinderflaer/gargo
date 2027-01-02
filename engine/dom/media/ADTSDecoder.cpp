/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ADTSDecoder.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include "MediaContainerType.h"
#include "PDMFactorySupport.h"

namespace mozilla {

/* static */
bool ADTSDecoder::IsEnabled() {
  return !PDMFactorySupport::IsTypeSupported("audio/mp4a-latm"_ns).isEmpty();
}

/* static */
bool ADTSDecoder::IsSupportedType(const MediaContainerType& aContainerType) {
#ifdef MOZ_FIREBLOOD_GECKO
  {
    const auto& s = aContainerType.Type().AsString();
    const int32_t fbRc = fb_dom_adts_is_mime_u8(
        reinterpret_cast<const uint8_t*>(s.BeginReading()),
        static_cast<uint64_t>(s.Length()));
    if (fbRc == 0) {
      return false;
    }
    if (fbRc == 1) {
      return IsEnabled() && (aContainerType.ExtendedType().Codecs().IsEmpty() ||
                             aContainerType.ExtendedType().Codecs() == "aac");
    }
  }
#endif
  if (aContainerType.Type() == MEDIAMIMETYPE("audio/aac") ||
      aContainerType.Type() == MEDIAMIMETYPE("audio/aacp") ||
      aContainerType.Type() == MEDIAMIMETYPE("audio/x-aac")) {
    return IsEnabled() && (aContainerType.ExtendedType().Codecs().IsEmpty() ||
                           aContainerType.ExtendedType().Codecs() == "aac");
  }

  return false;
}

/* static */
nsTArray<UniquePtr<TrackInfo>> ADTSDecoder::GetTracksInfo(
    const MediaContainerType& aType) {
  nsTArray<UniquePtr<TrackInfo>> tracks;
  if (!IsSupportedType(aType)) {
    return tracks;
  }

  tracks.AppendElement(
      CreateTrackInfoWithMIMETypeAndContainerTypeExtraParameters(
          "audio/mp4a-latm"_ns, aType));

  return tracks;
}

}  // namespace mozilla

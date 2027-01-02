/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "OggDecoder.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#include "MediaContainerType.h"
#include "MediaDecoder.h"
#include "mozilla/StaticPrefs_media.h"
#include "nsMimeTypes.h"

namespace mozilla {

/* static */
bool OggDecoder::IsSupportedType(const MediaContainerType& aContainerType) {
  if (!StaticPrefs::media_ogg_enabled()) {
    return false;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  {
    const auto& s = aContainerType.Type().AsString();
    const int32_t fbMime = fb_dom_ogg_is_mime_u8(
        reinterpret_cast<const uint8_t*>(s.BeginReading()),
        static_cast<uint64_t>(s.Length()));
    if (fbMime == 0) {
      return false;
    }
    if (fbMime < 0 && aContainerType.Type() != MEDIAMIMETYPE(AUDIO_OGG) &&
        aContainerType.Type() != MEDIAMIMETYPE("application/ogg")) {
      return false;
    }
  }
#else
  if (aContainerType.Type() != MEDIAMIMETYPE(AUDIO_OGG) &&
      aContainerType.Type() != MEDIAMIMETYPE("application/ogg")) {
    return false;
  }
#endif

  const MediaCodecs& codecs = aContainerType.ExtendedType().Codecs();
  if (codecs.IsEmpty()) {
    // Ogg guarantees that the only codecs it contained are supported.
    return true;
  }
  // Verify that all the codecs specified are ones that we expect that
  // we can play.
  for (const auto& codec : codecs.Range()) {
#ifdef MOZ_FIREBLOOD_GECKO
    const int32_t fbKind = fb_dom_ogg_codec_kind_u16(
        reinterpret_cast<const uint16_t*>(codec.BeginReading()),
        static_cast<uint64_t>(codec.Length()));
    if ((fbKind == 1 && MediaDecoder::IsOpusEnabled()) || fbKind == 2 ||
        fbKind == 3) {
      continue;
    }
    if (fbKind >= 0) {
      return false;
    }
#endif
    if ((MediaDecoder::IsOpusEnabled() && codec.EqualsLiteral("opus")) ||
        codec.EqualsLiteral("vorbis") || codec.EqualsLiteral("flac")) {
      continue;
    }
    // Some unsupported codec.
    return false;
  }
  return true;
}

/* static */
nsTArray<UniquePtr<TrackInfo>> OggDecoder::GetTracksInfo(
    const MediaContainerType& aType) {
  nsTArray<UniquePtr<TrackInfo>> tracks;
  if (!IsSupportedType(aType)) {
    return tracks;
  }

  const MediaCodecs& codecs = aType.ExtendedType().Codecs();
  if (codecs.IsEmpty()) {
    // Codecs must be specified for ogg as it can't be implied.
    return tracks;
  }

  for (const auto& codec : codecs.Range()) {
#ifdef MOZ_FIREBLOOD_GECKO
    const int32_t fbKind = fb_dom_ogg_codec_kind_u16(
        reinterpret_cast<const uint16_t*>(codec.BeginReading()),
        static_cast<uint64_t>(codec.Length()));
    if (fbKind == 1 || fbKind == 2 || fbKind == 3) {
      tracks.AppendElement(
          CreateTrackInfoWithMIMETypeAndContainerTypeExtraParameters(
              "audio/"_ns + NS_ConvertUTF16toUTF8(codec), aType));
      continue;
    }
    if (fbKind == 0) {
      continue;
    }
#endif
    if (codec.EqualsLiteral("opus") || codec.EqualsLiteral("vorbis") ||
        codec.EqualsLiteral("flac")) {
      tracks.AppendElement(
          CreateTrackInfoWithMIMETypeAndContainerTypeExtraParameters(
              "audio/"_ns + NS_ConvertUTF16toUTF8(codec), aType));
    }
  }
  return tracks;
}

}  // namespace mozilla

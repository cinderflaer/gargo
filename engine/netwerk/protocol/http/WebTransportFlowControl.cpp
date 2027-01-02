/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WebTransportFlowControl.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::net {

Maybe<CapsuleEncoder>
SenderFlowControlStreamType::CreateStreamsBlockedCapsule() {
  auto blockedNeeded = BlockedNeeded();
  if (!blockedNeeded) {
    return Nothing();
  }

  Capsule capsule = Capsule::WebTransportStreamsBlocked(
#ifdef MOZ_FIREBLOOD_GECKO
      *blockedNeeded,
      fb_http_wt_is_bidi(static_cast<int32_t>(mType),
                         static_cast<int32_t>(WebTransportStreamType::BiDi)) !=
          0);
#else
      *blockedNeeded, mType == WebTransportStreamType::BiDi);
#endif
  CapsuleEncoder encoder;
  encoder.EncodeCapsule(capsule);
  BlockedSent();
  return Some(encoder);
}

Maybe<CapsuleEncoder>
SenderFlowControlStreamId::CreateStreamDataBlockedCapsule() {
  auto blockedNeeded = BlockedNeeded();
  if (!blockedNeeded) {
    return Nothing();
  }

  Capsule capsule = Capsule::WebTransportStreamDataBlocked(*blockedNeeded, mId);
  CapsuleEncoder encoder;
  encoder.EncodeCapsule(capsule);
  BlockedSent();
  return Some(encoder);
}

Maybe<CapsuleEncoder>
SenderFlowControlSession::CreateSessionDataBlockedCapsule() {
  auto blockedNeeded = BlockedNeeded();
  if (!blockedNeeded) {
    return Nothing();
  }

  Capsule capsule = Capsule::WebTransportDataBlocked(*blockedNeeded);
  CapsuleEncoder encoder;
  encoder.EncodeCapsule(capsule);
  BlockedSent();
  return Some(encoder);
}

Maybe<CapsuleEncoder> ReceiverFlowControlStreamType::CreateMaxStreamsCapsule() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_http_wt_should_send(CapsuleNeeded() ? 1u : 0u)) {
#else
  if (!CapsuleNeeded()) {
#endif
    return Nothing();
  }

  uint64_t maxStreams = NextLimit();
  Capsule capsule = Capsule::WebTransportMaxStreams(
#ifdef MOZ_FIREBLOOD_GECKO
      maxStreams,
      fb_http_wt_is_bidi(static_cast<int32_t>(mType),
                         static_cast<int32_t>(WebTransportStreamType::BiDi)) !=
          0);
#else
      maxStreams, mType == WebTransportStreamType::BiDi);
#endif
  CapsuleEncoder encoder;
  encoder.EncodeCapsule(capsule);
  CapsuleSent(maxStreams);
  return Some(encoder);
}

Maybe<CapsuleEncoder>
ReceiverFlowControlStreamId::CreateMaxStreamDataCapsule() {
  if (!CapsuleNeeded()) {
    return Nothing();
  }

  uint64_t maxAllowed = NextLimit();
  Capsule capsule = Capsule::WebTransportMaxStreamData(maxAllowed, mId);
  CapsuleEncoder encoder;
  encoder.EncodeCapsule(capsule);
  CapsuleSent(maxAllowed);
  return Some(encoder);
}

Maybe<CapsuleEncoder> ReceiverFlowControlSession::CreateMaxDataCapsule() {
  if (!CapsuleNeeded()) {
    return Nothing();
  }

  uint64_t maxAllowed = NextLimit();
  Capsule capsule = Capsule::WebTransportMaxData(maxAllowed);
  CapsuleEncoder encoder;
  encoder.EncodeCapsule(capsule);
  CapsuleSent(maxAllowed);
  return Some(encoder);
}

}  // namespace mozilla::net

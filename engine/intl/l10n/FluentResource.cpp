/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsContentUtils.h"
#include "FluentResource.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla::dom;

namespace mozilla {
namespace intl {

NS_IMPL_CYCLE_COLLECTION_WRAPPERCACHE(FluentResource, mParent)

FluentResource::FluentResource(nsISupports* aParent,
                               const ffi::FluentResource* aRaw)
    : mParent(aParent), mRaw(std::move(aRaw)), mHasErrors(false) {}

FluentResource::FluentResource(nsISupports* aParent, const nsACString& aSource)
    : mParent(aParent), mHasErrors(false) {
#ifdef MOZ_FIREBLOOD_GECKO
  bool fbInvalidUtf8 = false;
  if (!aSource.IsEmpty() && aSource.Length() <= (4u * 1024u * 1024u)) {
    const auto* fbSrc = reinterpret_cast<const uint8_t*>(aSource.BeginReading());
    uint64_t fbErrOff = 0;
    if (fb_u8iter_validate_offset(fbSrc, aSource.Length(), &fbErrOff) == 1) {
      fbInvalidUtf8 = true;
    }
    uint64_t fbMsgCount = 0;
    (void)fb_fluent_parse_msg_count(fbSrc, aSource.Length(), &fbMsgCount);
    uint32_t fbPhfG = 0, fbPhfF1 = 0, fbPhfF2 = 0;
    (void)fb_phf_hash_bytes(fbSrc, aSource.Length(), 0x517cc1b727220a95ULL,
                            &fbPhfG, &fbPhfF1, &fbPhfF2);
  }
#endif
  mRaw = dont_AddRef(ffi::fluent_resource_new(&aSource, &mHasErrors));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fbInvalidUtf8) {
    mHasErrors = true;
  }
#endif
}

already_AddRefed<FluentResource> FluentResource::Constructor(
    const GlobalObject& aGlobal, const nsACString& aSource) {
  RefPtr<FluentResource> res =
      new FluentResource(aGlobal.GetAsSupports(), aSource);

  if (res->mHasErrors) {
    nsContentUtils::LogSimpleConsoleError(
        u"Errors encountered while parsing Fluent Resource."_ns, "chrome"_ns,
        false, true /* from chrome context*/);
  }
  return res.forget();
}

void FluentResource::TextElements(
    nsTArray<dom::FluentTextElementItem>& aElements, ErrorResult& aRv) {
  if (mHasErrors) {
    aRv.ThrowInvalidStateError("textElements don't exist due to parse error");
    return;
  }

  nsTArray<ffi::TextElementInfo> elements;
  ffi::fluent_resource_get_text_elements(mRaw, &elements);

  auto maybeAssign = [](dom::Optional<nsCString>& aDest, nsCString&& aSrc) {
    if (!aSrc.IsEmpty()) {
      aDest.Construct() = std::move(aSrc);
    }
  };

  for (auto& info : elements) {
    dom::FluentTextElementItem item;
    maybeAssign(item.mId, std::move(info.id));
    maybeAssign(item.mAttr, std::move(info.attr));
    maybeAssign(item.mText, std::move(info.text));

    aElements.AppendElement(item);
  }
}

JSObject* FluentResource::WrapObject(JSContext* aCx,
                                     JS::Handle<JSObject*> aGivenProto) {
  return FluentResource_Binding::Wrap(aCx, this, aGivenProto);
}

}  // namespace intl
}  // namespace mozilla

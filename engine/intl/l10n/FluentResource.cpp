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
    : mParent(aParent),
      mRaw(std::move(aRaw)),
#ifdef MOZ_FIREBLOOD_GECKO
      mHasErrors(fb_xpcom_flr_init_err_flag() != 0u) {}
#else
      mHasErrors(false) {}
#endif

FluentResource::FluentResource(nsISupports* aParent, const nsACString& aSource)
    : mParent(aParent), mHasErrors(false) {
  mRaw = dont_AddRef(ffi::fluent_resource_new(&aSource, &mHasErrors));
}

already_AddRefed<FluentResource> FluentResource::Constructor(
    const GlobalObject& aGlobal, const nsACString& aSource) {
  RefPtr<FluentResource> res =
      new FluentResource(aGlobal.GetAsSupports(), aSource);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_flr_ctor_has_errs(res->mHasErrors ? 1u : 0u) != 0u) {
#else
  if (res->mHasErrors) {
#endif
    nsContentUtils::LogSimpleConsoleError(
        u"Errors encountered while parsing Fluent Resource."_ns, "chrome"_ns,
        false, true /* from chrome context*/);
  }
  return res.forget();
}

void FluentResource::TextElements(
    nsTArray<dom::FluentTextElementItem>& aElements, ErrorResult& aRv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_flr_text_has_errs(mHasErrors ? 1u : 0u) != 0u) {
#else
  if (mHasErrors) {
#endif
    aRv.ThrowInvalidStateError("textElements don't exist due to parse error");
    return;
  }

  nsTArray<ffi::TextElementInfo> elements;
  ffi::fluent_resource_get_text_elements(mRaw, &elements);

  auto maybeAssign = [](dom::Optional<nsCString>& aDest, nsCString&& aSrc) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_flr_has_src_text(aSrc.IsEmpty() ? 1u : 0u) != 0u) {
#else
    if (!aSrc.IsEmpty()) {
#endif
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

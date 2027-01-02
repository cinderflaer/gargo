/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsBaseColorPicker.h"

#include "mozilla/dom/BrowsingContext.h"
#include "mozilla/dom/CanonicalBrowsingContext.h"
#include "nsThreadUtils.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

NS_IMETHODIMP
nsBaseColorPicker::Init(mozilla::dom::BrowsingContext* aBrowsingContext,
                        const nsAString& aTitle, const nsAString& aInitialColor,
                        const nsTArray<nsString>& aDefaultColors) {
  MOZ_ASSERT(
      aBrowsingContext,
      "Null browsingContext passed to colorpicker, no color picker for you!");

  mBrowsingContext = aBrowsingContext;
  mTitle = aTitle;
  mInitialColor = aInitialColor;
  return InitNative(aDefaultColors);
}

NS_IMETHODIMP
nsBaseColorPicker::Open(nsIColorPickerShownCallback* aCallback) {
  MOZ_ASSERT(aCallback);

#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t openAction = fb_widget_colorpicker_can_open(
      MaybeBlockColorPicker(aCallback) ? 1u : 0u, mCallback ? 1u : 0u);
  if (openAction == 0u) {
    return NS_OK;
  }
  if (openAction == 1u) {
    // It means Open has already been called: this is not allowed
    NS_WARNING("mCallback is already set. Open called twice?");
    return NS_ERROR_FAILURE;
  }
#else
  if (MaybeBlockColorPicker(aCallback)) {
    return NS_OK;
  }

  if (mCallback) {
    // It means Open has already been called: this is not allowed
    NS_WARNING("mCallback is already set. Open called twice?");
    return NS_ERROR_FAILURE;
  }
#endif
  mCallback = aCallback;

  return OpenNative();
}

bool nsBaseColorPicker::MaybeBlockColorPicker(
    nsIColorPickerShownCallback* aCallback) {
  MOZ_ASSERT(mBrowsingContext);

#ifdef MOZ_FIREBLOOD_GECKO
  uint8_t blockAction = fb_widget_colorpicker_should_block(
      mBrowsingContext->Canonical()->CanOpenModalPicker() ? 1u : 0u,
      aCallback ? 1u : 0u);
  if (blockAction != 0u) {
    if (blockAction == 2u) {
      // Color pickers are disabled, so we answer the callback with
      // empty string.
      NS_DispatchToCurrentThread(mozilla::NewRunnableMethod<const nsAString&>(
          "nsBaseColorPicker::CallbackWithEmptyString", aCallback,
          &nsIColorPickerShownCallback::Done, EmptyString()));
    }
    return true;
  }
#else
  if (!mBrowsingContext->Canonical()->CanOpenModalPicker()) {
    if (aCallback) {
      // Color pickers are disabled, so we answer the callback with
      // empty string.
      NS_DispatchToCurrentThread(mozilla::NewRunnableMethod<const nsAString&>(
          "nsBaseColorPicker::CallbackWithEmptyString", aCallback,
          &nsIColorPickerShownCallback::Done, EmptyString()));
    }
    return true;
  }
#endif

  return false;
}

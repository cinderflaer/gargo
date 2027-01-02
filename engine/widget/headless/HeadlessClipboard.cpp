/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "HeadlessClipboard.h"

#include "imgIContainer.h"
#include "imgITools.h"
#include "nsCOMPtr.h"
#include "nsComponentManagerUtils.h"
#include "nsIInputStream.h"
#include "nsISupportsPrimitives.h"
#include "nsStreamUtils.h"
#include "nsStringStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla::widget {

NS_IMPL_ISUPPORTS_INHERITED0(HeadlessClipboard, nsBaseClipboard)

HeadlessClipboard::HeadlessClipboard()
    : nsBaseClipboard(mozilla::dom::ClipboardCapabilities(
          true /* supportsSelectionClipboard */,
          true /* supportsFindClipboard */,
          true /* supportsSelectionCache */)) {
  for (auto& clipboard : mClipboards) {
    clipboard = std::make_unique<HeadlessClipboardData>();
  }
}

static nsresult EncodeImageAsPNG(imgIContainer* aImage,
                                 nsTArray<uint8_t>& aPNG) {
  nsCOMPtr<imgITools> imgTools =
      do_CreateInstance("@mozilla.org/image/tools;1");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hcb_no_img_tools(imgTools ? 1 : 0) != 0) {
#else
  if (!imgTools) {
#endif
    return NS_ERROR_FAILURE;
  }

  nsCOMPtr<nsIInputStream> stream;
  nsresult rv = imgTools->EncodeImage(aImage, nsLiteralCString(kPNGImageMime),
                                      u""_ns, getter_AddRefs(stream));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hcb_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) {
#else
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hcb_no_stream(stream ? 1 : 0) != 0) {
#else
  if (!stream) {
#endif
    return NS_ERROR_FAILURE;
  }

  return NS_ConsumeStream(stream, UINT32_MAX, aPNG);
}

NS_IMETHODIMP
HeadlessClipboard::SetNativeClipboardData(nsITransferable* aTransferable,
                                          ClipboardType aWhichClipboard) {
  MOZ_DIAGNOSTIC_ASSERT(aTransferable);
  MOZ_DIAGNOSTIC_ASSERT(
      nsIClipboard::IsClipboardTypeSupported(aWhichClipboard));

  // Clear out the clipboard in order to set the new data.
  EmptyNativeClipboardData(aWhichClipboard);

  nsTArray<nsCString> flavors;
  nsresult rv = aTransferable->FlavorsTransferableCanExport(flavors);
  if (NS_FAILED(rv)) {
    return rv;
  }

  auto& clipboard = mClipboards[aWhichClipboard];
  MOZ_ASSERT(clipboard);

  for (const auto& flavor : flavors) {
    const bool isText = flavor.EqualsLiteral(kTextMime);
    const bool isHTML = flavor.EqualsLiteral(kHTMLMime);
    const bool isImage = flavor.EqualsLiteral(kNativeImageMime);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_hcb_skip_flavor(isText ? 1 : 0, isHTML ? 1 : 0,
                                  isImage ? 1 : 0) != 0) {
#else
    if (!isText && !isHTML && !isImage) {
#endif
      continue;
    }

    nsCOMPtr<nsISupports> data;
    rv = aTransferable->GetTransferData(flavor.get(), getter_AddRefs(data));
    if (NS_FAILED(rv)) {
      continue;
    }

    if (isImage) {
      nsCOMPtr<imgIContainer> image = do_QueryInterface(data);
      nsTArray<uint8_t> png;
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_widget_hcb_has_img_png(
              image ? 1 : 0,
              (image && NS_SUCCEEDED(EncodeImageAsPNG(image, png))) ? 1 : 0) !=
          0) {
#else
      if (image && NS_SUCCEEDED(EncodeImageAsPNG(image, png))) {
#endif
        clipboard->SetPNG(std::move(png));
      }
      continue;
    }

    nsCOMPtr<nsISupportsString> wideString = do_QueryInterface(data);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_hcb_no_wide_str(wideString ? 1 : 0) != 0) {
#else
    if (!wideString) {
#endif
      continue;
    }

    nsAutoString utf16string;
    wideString->GetData(utf16string);
#ifdef MOZ_FIREBLOOD_GECKO
    fb_widget_hcb_is_text_data(isText ? 1 : 0) != 0
        ? clipboard->SetText(utf16string)
        : clipboard->SetHTML(utf16string);
#else
    isText ? clipboard->SetText(utf16string) : clipboard->SetHTML(utf16string);
#endif
  }

  return NS_OK;
}

mozilla::Result<nsCOMPtr<nsISupports>, nsresult>
HeadlessClipboard::GetNativeClipboardData(const nsACString& aFlavor,
                                          ClipboardType aWhichClipboard,
                                          uint64_t aThreshold) {
  MOZ_DIAGNOSTIC_ASSERT(
      nsIClipboard::IsClipboardTypeSupported(aWhichClipboard));

  auto& clipboard = mClipboards[aWhichClipboard];
  MOZ_ASSERT(clipboard);

  if (aFlavor.EqualsLiteral(kPNGImageMime)) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_hcb_no_png(clipboard->HasPNG() ? 1 : 0) != 0) {
#else
    if (!clipboard->HasPNG()) {
#endif
      return nsCOMPtr<nsISupports>{};
    }

    nsCOMPtr<nsIInputStream> stream;
    nsresult rv = NS_NewByteInputStream(getter_AddRefs(stream),
                                        clipboard->GetPNG().Clone());
    if (NS_WARN_IF(NS_FAILED(rv))) {
      return nsCOMPtr<nsISupports>{};
    }
    return nsCOMPtr<nsISupports>(std::move(stream));
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hcb_unsupported_flavor(
          aFlavor.EqualsLiteral(kTextMime) ? 1 : 0,
          aFlavor.EqualsLiteral(kHTMLMime) ? 1 : 0) != 0) {
#else
  if (!aFlavor.EqualsLiteral(kTextMime) && !aFlavor.EqualsLiteral(kHTMLMime)) {
#endif
    return nsCOMPtr<nsISupports>{};
  }

  bool isText = aFlavor.EqualsLiteral(kTextMime);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hcb_missing_data(isText ? 1 : 0, clipboard->HasText() ? 1 : 0,
                                 clipboard->HasHTML() ? 1 : 0) != 0) {
#else
  if (!(isText ? clipboard->HasText() : clipboard->HasHTML())) {
#endif
    return nsCOMPtr<nsISupports>{};
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_hcb_too_big(
          aThreshold, isText ? 1 : 0,
          (aThreshold && isText) ? clipboard->GetText().Length() : 0) != 0) {
#else
  if (aThreshold && isText && clipboard->GetText().Length() > aThreshold) {
#endif
    return mozilla::Err(NS_ERROR_CLIPBOARD_TOO_BIG);
  }

  nsresult rv;
  nsCOMPtr<nsISupportsString> dataWrapper =
      do_CreateInstance(NS_SUPPORTS_STRING_CONTRACTID, &rv);
  rv = dataWrapper->SetData(isText ? clipboard->GetText()
                                   : clipboard->GetHTML());
  if (NS_WARN_IF(NS_FAILED(rv))) {
    return nsCOMPtr<nsISupports>{};
  }

  return nsCOMPtr<nsISupports>(std::move(dataWrapper));
}

nsresult HeadlessClipboard::EmptyNativeClipboardData(
    ClipboardType aWhichClipboard) {
  MOZ_DIAGNOSTIC_ASSERT(
      nsIClipboard::IsClipboardTypeSupported(aWhichClipboard));
  auto& clipboard = mClipboards[aWhichClipboard];
  MOZ_ASSERT(clipboard);
  clipboard->Clear();
  return NS_OK;
}

mozilla::Result<int32_t, nsresult>
HeadlessClipboard::GetNativeClipboardSequenceNumber(
    ClipboardType aWhichClipboard) {
  MOZ_DIAGNOSTIC_ASSERT(
      nsIClipboard::IsClipboardTypeSupported(aWhichClipboard));
  auto& clipboard = mClipboards[aWhichClipboard];
  MOZ_ASSERT(clipboard);
  return clipboard->GetChangeCount();
  ;
}

mozilla::Result<bool, nsresult>
HeadlessClipboard::HasNativeClipboardDataMatchingFlavors(
    const nsTArray<nsCString>& aFlavorList, ClipboardType aWhichClipboard) {
  MOZ_DIAGNOSTIC_ASSERT(
      nsIClipboard::IsClipboardTypeSupported(aWhichClipboard));

  auto& clipboard = mClipboards[aWhichClipboard];
  MOZ_ASSERT(clipboard);

  // Retrieve the union of all aHasType in aFlavorList
  for (auto& flavor : aFlavorList) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_widget_hcb_match_text(flavor.EqualsLiteral(kTextMime) ? 1 : 0,
                                 clipboard->HasText() ? 1 : 0) != 0 ||
        fb_widget_hcb_match_html(flavor.EqualsLiteral(kHTMLMime) ? 1 : 0,
                                 clipboard->HasHTML() ? 1 : 0) != 0 ||
        fb_widget_hcb_match_png(flavor.EqualsLiteral(kPNGImageMime) ? 1 : 0,
                                clipboard->HasPNG() ? 1 : 0) != 0) {
#else
    if ((flavor.EqualsLiteral(kTextMime) && clipboard->HasText()) ||
        (flavor.EqualsLiteral(kHTMLMime) && clipboard->HasHTML()) ||
        (flavor.EqualsLiteral(kPNGImageMime) && clipboard->HasPNG())) {
#endif
      return true;
    }
  }
  return false;
}

}  // namespace mozilla::widget

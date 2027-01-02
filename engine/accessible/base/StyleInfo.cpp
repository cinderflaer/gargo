/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "StyleInfo.h"

#include "nsStyleConsts.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::a11y;

void StyleInfo::FormatColor(const nscolor& aValue, nsAString& aFormattedValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  char16_t rgbBuf[20];
  uint64_t rgbLen = 0;
  if (fb_widget_a11y_format_rgb_u16(
          NS_GET_R(aValue), NS_GET_G(aValue), NS_GET_B(aValue),
          reinterpret_cast<uint16_t*>(rgbBuf), 20, &rgbLen)) {
    aFormattedValue.Append(rgbBuf, static_cast<uint32_t>(rgbLen));
    return;
  }
#endif
  // Combine the string like rgb(R, G, B) from nscolor.
  // FIXME: What about the alpha channel?
  aFormattedValue.AppendLiteral("rgb(");
  aFormattedValue.AppendInt(NS_GET_R(aValue));
  aFormattedValue.AppendLiteral(", ");
  aFormattedValue.AppendInt(NS_GET_G(aValue));
  aFormattedValue.AppendLiteral(", ");
  aFormattedValue.AppendInt(NS_GET_B(aValue));
  aFormattedValue.Append(')');
}

already_AddRefed<nsAtom> StyleInfo::TextDecorationStyleToAtom(
    StyleTextDecorationStyle aValue) {
  // TODO: When these are enum classes that rust also understands we should just
  // make an FFI call here.
  // TODO: These should probably be static atoms.
#ifdef MOZ_FIREBLOOD_GECKO
  switch (fb_widget_a11y_text_dec_style_kind(
      static_cast<uint32_t>(aValue),
      static_cast<uint32_t>(StyleTextDecorationStyle::None),
      static_cast<uint32_t>(StyleTextDecorationStyle::Solid),
      static_cast<uint32_t>(StyleTextDecorationStyle::Double),
      static_cast<uint32_t>(StyleTextDecorationStyle::Dotted),
      static_cast<uint32_t>(StyleTextDecorationStyle::Dashed),
      static_cast<uint32_t>(StyleTextDecorationStyle::Wavy))) {
    case 1:
      return NS_Atomize("-moz-none");
    case 2:
      return NS_Atomize("solid");
    case 3:
      return NS_Atomize("double");
    case 4:
      return NS_Atomize("dotted");
    case 5:
      return NS_Atomize("dashed");
    case 6:
      return NS_Atomize("wavy");
    default:
      MOZ_ASSERT_UNREACHABLE("Unknown decoration style");
      return nullptr;
  }
#else
  switch (aValue) {
    case StyleTextDecorationStyle::None:
      return NS_Atomize("-moz-none");
    case StyleTextDecorationStyle::Solid:
      return NS_Atomize("solid");
    case StyleTextDecorationStyle::Double:
      return NS_Atomize("double");
    case StyleTextDecorationStyle::Dotted:
      return NS_Atomize("dotted");
    case StyleTextDecorationStyle::Dashed:
      return NS_Atomize("dashed");
    case StyleTextDecorationStyle::Wavy:
      return NS_Atomize("wavy");
    default:
      MOZ_ASSERT_UNREACHABLE("Unknown decoration style");
      break;
  }

  return nullptr;
#endif
}

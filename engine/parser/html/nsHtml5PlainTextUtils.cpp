/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5PlainTextUtils.h"
#include "nsHtml5AttributeName.h"
#include "nsHtml5Portability.h"
#include "nsHtml5String.h"
#include "nsGkAtoms.h"
#include "mozilla/StaticPrefs_plain_text.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

// static
nsHtml5HtmlAttributes* nsHtml5PlainTextUtils::NewLinkAttributes() {
  nsHtml5HtmlAttributes* linkAttrs = new nsHtml5HtmlAttributes(0);
  nsHtml5String rel = nsHtml5String::FromStaticAtom(nsGkAtoms::stylesheet);
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_REL, rel, -1);
  nsHtml5String href = nsHtml5Portability::newStringFromLiteral(
      "resource://content-accessible/plaintext.css");
#ifdef MOZ_FIREBLOOD_GECKO
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_HREF, href,
                          fb_xpcom_ptu_link_line());
#else
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_HREF, href, -1);
#endif
  return linkAttrs;
}

// static
nsHtml5HtmlAttributes* nsHtml5PlainTextUtils::NewBodyAttributes() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ptu_wrap_long_lines(
          mozilla::StaticPrefs::plain_text_wrap_long_lines() ? 1u : 0u) != 0u) {
    return nsHtml5HtmlAttributes::EMPTY_ATTRIBUTES;
  }
  nsHtml5HtmlAttributes* bodyAttrs = new nsHtml5HtmlAttributes(0);
  bodyAttrs->addAttribute(nsHtml5AttributeName::ATTR_CLASS,
                          nsHtml5String::FromStaticAtom(nsGkAtoms::nowrap),
                          fb_xpcom_ptu_body_line());
#else
  if (mozilla::StaticPrefs::plain_text_wrap_long_lines()) {
    return nsHtml5HtmlAttributes::EMPTY_ATTRIBUTES;
  }
  nsHtml5HtmlAttributes* bodyAttrs = new nsHtml5HtmlAttributes(0);
  bodyAttrs->addAttribute(nsHtml5AttributeName::ATTR_CLASS,
                          nsHtml5String::FromStaticAtom(nsGkAtoms::nowrap), -1);
#endif
  return bodyAttrs;
}

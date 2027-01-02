/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5ViewSourceUtils.h"
#include "nsHtml5AttributeName.h"
#include "nsHtml5String.h"
#include "mozilla/StaticPrefs_view_source.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

// static
nsHtml5HtmlAttributes* nsHtml5ViewSourceUtils::NewBodyAttributes() {
  nsHtml5HtmlAttributes* bodyAttrs = new nsHtml5HtmlAttributes(0);
  nsHtml5String id = nsHtml5String::FromStaticAtom(nsGkAtoms::viewsource);
#ifdef MOZ_FIREBLOOD_GECKO
  bodyAttrs->addAttribute(nsHtml5AttributeName::ATTR_ID, id,
                          fb_xpcom_vsu_body_line());
#else
  bodyAttrs->addAttribute(nsHtml5AttributeName::ATTR_ID, id, -1);
#endif

  int32_t tabSize = mozilla::StaticPrefs::view_source_tab_size();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_vsu_has_tab_size(tabSize) != 0u) {
#else
  if (tabSize > 0) {
#endif
    nsString style;
    style.AssignLiteral("tab-size: ");
    style.AppendInt(tabSize);
    bodyAttrs->addAttribute(nsHtml5AttributeName::ATTR_STYLE,
                            nsHtml5String::FromString(style), -1);
  }

  return bodyAttrs;
}

// static
nsHtml5HtmlAttributes* nsHtml5ViewSourceUtils::NewLinkAttributes() {
  nsHtml5HtmlAttributes* linkAttrs = new nsHtml5HtmlAttributes(0);
  nsHtml5String rel = nsHtml5String::FromStaticAtom(nsGkAtoms::stylesheet);
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_REL, rel, -1);
  nsHtml5String type = nsHtml5Portability::newStringFromLiteral("text/css");
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_TYPE, type, -1);
  nsHtml5String href = nsHtml5Portability::newStringFromLiteral(
      "resource://content-accessible/viewsource.css");
#ifdef MOZ_FIREBLOOD_GECKO
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_HREF, href,
                          fb_xpcom_vsu_link_line());
#else
  linkAttrs->addAttribute(nsHtml5AttributeName::ATTR_HREF, href, -1);
#endif
  return linkAttrs;
}

// static
nsHtml5HtmlAttributes* nsHtml5ViewSourceUtils::NewMetaViewportAttributes() {
  nsHtml5HtmlAttributes* metaVpAttrs = new nsHtml5HtmlAttributes(0);
  nsHtml5String name = nsHtml5String::FromStaticAtom(nsGkAtoms::viewport);
  metaVpAttrs->addAttribute(nsHtml5AttributeName::ATTR_NAME, name, -1);
  nsHtml5String content =
      nsHtml5Portability::newStringFromLiteral("width=device-width");
#ifdef MOZ_FIREBLOOD_GECKO
  metaVpAttrs->addAttribute(nsHtml5AttributeName::ATTR_CONTENT, content,
                            fb_xpcom_vsu_meta_line());
#else
  metaVpAttrs->addAttribute(nsHtml5AttributeName::ATTR_CONTENT, content, -1);
#endif
  return metaVpAttrs;
}

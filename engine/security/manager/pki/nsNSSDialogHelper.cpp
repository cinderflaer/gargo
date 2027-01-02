/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsNSSDialogHelper.h"

#include "mozIDOMWindow.h"
#include "mozilla/dom/ScriptSettings.h"
#include "nsCOMPtr.h"
#include "nsIWindowWatcher.h"
#include "nsServiceManagerUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static const char kOpenDialogParam[] = "centerscreen,chrome,modal,titlebar";
static const char kOpenWindowParam[] = "centerscreen,chrome,titlebar";

nsresult nsNSSDialogHelper::openDialog(mozIDOMWindowProxy* window,
                                       const char* url, nsISupports* params,
                                       bool modal) {
  nsresult rv;
  nsCOMPtr<nsIWindowWatcher> windowWatcher =
      do_GetService(NS_WINDOWWATCHER_CONTRACTID, &rv);
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_ndh_watcher_ok(NS_FAILED(rv) ? 1u : 0u)) return rv;
#else
  if (NS_FAILED(rv)) return rv;
#endif

  nsCOMPtr<mozIDOMWindowProxy> parent = window;

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_sec_ndh_need_active_win(parent ? 1u : 0u)) {
    windowWatcher->GetActiveWindow(getter_AddRefs(parent));
  }
#else
  if (!parent) {
    windowWatcher->GetActiveWindow(getter_AddRefs(parent));
  }
#endif

  // We're loading XUL into this window, and it's happening on behalf of the
  // system, not on behalf of content. Make sure the initial about:blank window
  // gets a system principal, otherwise we'll bork when trying to wrap the
  // nsIKeyGenThread |arguments| property into the unprivileged scoope.
  MOZ_ASSERT(!strncmp("chrome://", url, strlen("chrome://")));
  mozilla::dom::AutoNoJSAPI nojsapi;

  nsCOMPtr<mozIDOMWindowProxy> newWindow;
#ifdef MOZ_FIREBLOOD_GECKO
  rv = windowWatcher->OpenWindow(
      parent, nsDependentCString(url), u"_blank"_ns,
      nsDependentCString(fb_sec_ndh_pick_modal(modal ? 1u : 0u)
                             ? kOpenDialogParam
                             : kOpenWindowParam),
      params, getter_AddRefs(newWindow));
#else
  rv = windowWatcher->OpenWindow(
      parent, nsDependentCString(url), u"_blank"_ns,
      nsDependentCString(modal ? kOpenDialogParam : kOpenWindowParam), params,
      getter_AddRefs(newWindow));
#endif
  return rv;
}

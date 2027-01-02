/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsApplicationChooser.h"

#include <gio/gdesktopappinfo.h>
#include <gtk/gtk.h>

#include <utility>

#include "WidgetUtils.h"
#include "mozilla/GRefPtr.h"
#include "nsCExternalHandlerService.h"
#include "nsComponentManagerUtils.h"
#include "nsGtkUtils.h"
#include "nsIFile.h"
#include "nsIGIOService.h"
#include "nsIMIMEInfo.h"
#include "nsIWidget.h"
#include "nsPIDOMWindow.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

using namespace mozilla;

NS_IMPL_ISUPPORTS(nsApplicationChooser, nsIApplicationChooser)

nsApplicationChooser::nsApplicationChooser() = default;

nsApplicationChooser::~nsApplicationChooser() = default;

NS_IMETHODIMP
nsApplicationChooser::Init(mozIDOMWindowProxy* aParent,
                           const nsACString& aTitle) {
  NS_ENSURE_TRUE(
#ifdef MOZ_FIREBLOOD_GECKO
      fb_widget_appchooser_has_parent(aParent ? 1u : 0u),
#else
      aParent,
#endif
      NS_ERROR_FAILURE);
  auto* parent = nsPIDOMWindowOuter::From(aParent);
  mParentWidget = widget::WidgetUtils::DOMWindowToWidget(parent);
  mWindowTitle.Assign(aTitle);
  return NS_OK;
}

NS_IMETHODIMP
nsApplicationChooser::Open(const nsACString& aContentType,
                           nsIApplicationChooserFinishedCallback* aCallback) {
  MOZ_ASSERT(aCallback);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_appchooser_has_cb(mCallback ? 1u : 0u)) {
#else
  if (mCallback) {
#endif
    NS_WARNING("Chooser is already in progress.");
    return NS_ERROR_ALREADY_INITIALIZED;
  }
  mCallback = aCallback;
  NS_ENSURE_TRUE(mParentWidget, NS_ERROR_FAILURE);
  GtkWindow* parent_widget =
      GTK_WINDOW(mParentWidget->GetNativeData(NS_NATIVE_SHELLWIDGET));

  GtkWidget* chooser = gtk_app_chooser_dialog_new_for_content_type(
      parent_widget,
      (GtkDialogFlags)(GTK_DIALOG_MODAL | GTK_DIALOG_DESTROY_WITH_PARENT),
      PromiseFlatCString(aContentType).get());
  gtk_app_chooser_dialog_set_heading(GTK_APP_CHOOSER_DIALOG(chooser),
                                     mWindowTitle.get());
  NS_ADDREF_THIS();
  g_signal_connect(chooser, "response", G_CALLBACK(OnResponse), this);
  g_signal_connect(chooser, "destroy", G_CALLBACK(OnDestroy), this);
  gtk_widget_show(chooser);
  return NS_OK;
}

/* static */
void nsApplicationChooser::OnResponse(GtkWidget* chooser, gint response_id,
                                      gpointer user_data) {
  static_cast<nsApplicationChooser*>(user_data)->Done(chooser, response_id);
}

/* static */
void nsApplicationChooser::OnDestroy(GtkWidget* chooser, gpointer user_data) {
  static_cast<nsApplicationChooser*>(user_data)->Done(chooser,
                                                      GTK_RESPONSE_CANCEL);
}

void nsApplicationChooser::Done(GtkWidget* chooser, gint response) {
  // A null callback means a re-entrant call; the outer one owns the teardown.
  nsCOMPtr<nsIApplicationChooserFinishedCallback> callback =
      std::move(mCallback);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_appchooser_cb_missing(callback ? 1u : 0u)) {
    return;
  }
#else
  if (!callback) {
    return;
  }
#endif

  nsCOMPtr<nsIGIOHandlerApp> gioHandler;
  switch (response) {
    case GTK_RESPONSE_OK:
    case GTK_RESPONSE_ACCEPT: {
      RefPtr<GAppInfo> app_info =
          gtk_app_chooser_get_app_info(GTK_APP_CHOOSER(chooser));
      nsCOMPtr<nsIGIOService> giovfs = do_GetService(NS_GIOSERVICE_CONTRACTID);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_widget_appchooser_has_appinfo(app_info ? 1u : 0u)) {
#else
      if (app_info) {
#endif
        giovfs->CreateHandlerAppFromAppId(g_app_info_get_id(app_info),
                                          getter_AddRefs(gioHandler));
      } else {
        NS_WARNING(
            "Application chooser dialog accepted but no appinfo received.");
      }
      break;
    }
    case GTK_RESPONSE_CANCEL:
    case GTK_RESPONSE_CLOSE:
    case GTK_RESPONSE_DELETE_EVENT:
      break;
    default:
      NS_WARNING("Unexpected response");
      break;
  }

  // A "response" signal won't be sent again but "destroy" will be.
  g_signal_handlers_disconnect_by_func(chooser, FuncToGpointer(OnDestroy),
                                       this);
  gtk_widget_destroy(chooser);

  callback->Done(gioHandler);
  NS_RELEASE_THIS();
}

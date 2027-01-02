/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsDBusRemoteClient.h"
#include "RemoteUtils.h"
#include "nsAppRunner.h"
#include "mozilla/XREAppData.h"
#include "mozilla/Logging.h"
#include "mozilla/Base64.h"
#include "nsPrintfCString.h"
#include "mozilla/GUniquePtr.h"
#include "nsAppShell.h"
#include "mozilla/GRefPtr.h"

#include <dbus/dbus.h>

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#undef LOG
#ifdef MOZ_LOGGING
static mozilla::LazyLogModule sRemoteLm("nsDBusRemoteClient");
#  define LOG(str, ...) \
    MOZ_LOG(sRemoteLm, mozilla::LogLevel::Debug, (str, ##__VA_ARGS__))
#else
#  define LOG(...)
#endif

using namespace mozilla;

nsDBusRemoteClient::nsDBusRemoteClient(nsACString& aStartupToken)
    : mStartupToken(aStartupToken) {
  LOG("nsDBusRemoteClient::nsDBusRemoteClient");
}

nsDBusRemoteClient::~nsDBusRemoteClient() {
  LOG("nsDBusRemoteClient::~nsDBusRemoteClient");
}

nsresult nsDBusRemoteClient::SendCommandLine(const char* /*aProgram*/,
                                             const char* aProfile, int32_t argc,
                                             const char** argv,
                                             bool /*aRaise*/) {
  // aRaise is unused on this platform.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dbrc_has_profile(aProfile != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_TRUE(aProfile, NS_ERROR_INVALID_ARG);
#endif

  LOG("nsDBusRemoteClient::SendCommandLine");

  int commandLineLength;
  mozilla::UniquePtr<char[]> commandLine = ConstructCommandLine(
      argc, argv,
      mStartupToken.IsEmpty() ? nullptr
                              : PromiseFlatCString(mStartupToken).get(),
      &commandLineLength);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dbrc_has_cmdline(commandLine != nullptr ? 1 : 0) == 0) {
    LOG("  failed to create command line");
    return NS_ERROR_FAILURE;
  }
#else
  if (!commandLine) {
    LOG("  failed to create command line");
    return NS_ERROR_FAILURE;
  }
#endif

  nsresult rv =
      DoSendDBusCommandLine(aProfile, commandLine.get(), commandLineLength);

  LOG("DoSendDBusCommandLine %s", NS_SUCCEEDED(rv) ? "OK" : "FAILED");
  return rv;
}

bool nsDBusRemoteClient::GetRemoteDestinationName(const char* aProgram,
                                                  const char* aProfile,
                                                  nsCString& aDestinationName) {
  // We have a profile name - just create the destination.
  // D-Bus names can contain only [a-z][A-Z][0-9]_
  // characters so adjust the profile string properly.
  nsAutoCString profileName;
  nsresult rv = mozilla::Base64Encode(nsAutoCString(aProfile), profileName);
  NS_ENSURE_SUCCESS(rv, false);

  mozilla::XREAppData::SanitizeNameForDBus(profileName);

  aDestinationName =
      nsPrintfCString("org.mozilla.%s.%s", aProgram, profileName.get());
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dbrc_name_too_long(
          static_cast<uint64_t>(aDestinationName.Length()),
          static_cast<uint64_t>(DBUS_MAXIMUM_NAME_LENGTH)) != 0)
    aDestinationName.Truncate(DBUS_MAXIMUM_NAME_LENGTH);

  if (fb_media_dbrc_is_valid_name(g_dbus_is_name(aDestinationName.get()) ? 1
                                                                         : 0) ==
      0) {
    // We don't have a valid busName yet - try to create a default one.
    aDestinationName =
        nsPrintfCString("org.mozilla.%s.%s", aProgram, "default");
    if (fb_media_dbrc_is_valid_name(
            g_dbus_is_name(aDestinationName.get()) ? 1 : 0) == 0) {
      // We failed completely to get a valid bus name - just quit.
      LOG("  failed to validate profile DBus name");
      return false;
    }
  }
#else
  if (aDestinationName.Length() > DBUS_MAXIMUM_NAME_LENGTH)
    aDestinationName.Truncate(DBUS_MAXIMUM_NAME_LENGTH);

  if (!g_dbus_is_name(aDestinationName.get())) {
    // We don't have a valid busName yet - try to create a default one.
    aDestinationName =
        nsPrintfCString("org.mozilla.%s.%s", aProgram, "default");
    if (!g_dbus_is_name(aDestinationName.get())) {
      // We failed completely to get a valid bus name - just quit.
      LOG("  failed to validate profile DBus name");
      return false;
    }
  }
#endif

  return true;
}

nsresult nsDBusRemoteClient::DoSendDBusCommandLine(const char* aProfile,
                                                   const char* aBuffer,
                                                   int aLength) {
  LOG("nsDBusRemoteClient::DoSendDBusCommandLine()");

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dbrc_has_appdata(gAppData != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!gAppData) {
    return NS_ERROR_FAILURE;
  }
#endif

  nsAutoCString appName;
  gAppData->GetDBusAppName(appName);

  nsAutoCString destinationName;
  if (!GetRemoteDestinationName(appName.get(), aProfile, destinationName)) {
    LOG("  failed to get remote destination name");
    return NS_ERROR_FAILURE;
  }

  nsAutoCString pathName;
  pathName = nsPrintfCString("/org/mozilla/%s/Remote", appName.get());

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dbrc_is_valid_path(
          g_variant_is_object_path(pathName.get()) ? 1 : 0) == 0) {
    LOG("  failed to validate path name");
    return NS_ERROR_FAILURE;
  }
#else
  if (!g_variant_is_object_path(pathName.get())) {
    LOG("  failed to validate path name");
    return NS_ERROR_FAILURE;
  }
#endif

  nsAutoCString remoteInterfaceName;
  remoteInterfaceName = nsPrintfCString("org.mozilla.%s", appName.get());

  LOG("  DBus destination: %s\n", destinationName.get());
  LOG("  DBus path: %s\n", pathName.get());
  LOG("  DBus interface: %s\n", remoteInterfaceName.get());

  nsAppShell::DBusConnectionCheck();
  // Don't load properties and such, in order not to block on the target
  // instance.
  RefPtr<GDBusProxy> proxy = dont_AddRef(g_dbus_proxy_new_for_bus_sync(
      G_BUS_TYPE_SESSION,
      GDBusProxyFlags(G_DBUS_PROXY_FLAGS_DO_NOT_LOAD_PROPERTIES |
                      G_DBUS_PROXY_FLAGS_DO_NOT_CONNECT_SIGNALS |
                      G_DBUS_PROXY_FLAGS_DO_NOT_AUTO_START),
      nullptr, destinationName.get(), pathName.get(), remoteInterfaceName.get(),
      nullptr, nullptr));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_dbrc_has_proxy(proxy != nullptr ? 1 : 0) == 0) {
    LOG("  failed to create DBus proxy");
    return NS_ERROR_FAILURE;
  }

  GUniquePtr<gchar> owner(g_dbus_proxy_get_name_owner(proxy));
  if (fb_media_dbrc_has_owner(owner != nullptr ? 1 : 0) == 0) {
    LOG("  no running instance");
    return NS_ERROR_NOT_AVAILABLE;
  }
#else
  if (!proxy) {
    LOG("  failed to create DBus proxy");
    return NS_ERROR_FAILURE;
  }

  GUniquePtr<gchar> owner(g_dbus_proxy_get_name_owner(proxy));
  if (!owner) {
    LOG("  no running instance");
    return NS_ERROR_NOT_AVAILABLE;
  }
#endif

  RefPtr<GVariant> params = dont_AddRef(g_variant_ref_sink(g_variant_new(
      "(@ay)",
      g_variant_new_fixed_array(G_VARIANT_TYPE_BYTE, aBuffer, aLength, 1))));

  // We don't use AsyncDBus because on startup XPCOM is not yet running, and we
  // exit right away.
  g_dbus_proxy_call(
      proxy, "OpenURL", params, G_DBUS_CALL_FLAGS_NONE, -1, nullptr,
      [](GObject* aSource, GAsyncResult* aResult, gpointer) {
        GUniquePtr<GError> error;
        RefPtr<GVariant> reply = dont_AddRef(g_dbus_proxy_call_finish(
            G_DBUS_PROXY(aSource), aResult, getter_Transfers(error)));
        if (!reply) {
          LOG("  failed to OpenURL: %s", error->message);
        }
      },
      nullptr);
  // Same, let's make sure the connection is flushed since we might just exit
  // right away.
  g_dbus_connection_flush_sync(g_dbus_proxy_get_connection(proxy), nullptr,
                               nullptr);
  return NS_OK;
}

/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "LocaleService.h"

#include "mozilla/ClearOnShutdown.h"
#include "mozilla/DebugOnly.h"
#include "mozilla/Omnijar.h"
#include "mozilla/Preferences.h"
#include "mozilla/Services.h"
#include "mozilla/StaticPrefs_privacy.h"
#include "mozilla/intl/AppDateTimeFormat.h"
#include "mozilla/intl/Locale.h"
#include "mozilla/intl/FluentBindings.h"
#include "mozilla/intl/OSPreferences.h"
#include "mozilla/intl/RegistryBindings.h"
#include "mozilla/intl/locale_service_glue_generated.h"
#include "nsContentUtils.h"
#include "nsDirectoryService.h"
#include "nsDirectoryServiceDefs.h"
#include "nsIObserverService.h"
#include "nsStringEnumerator.h"
#include "nsRFPService.h"
#include "nsXULAppAPI.h"
#include "nsZipArchive.h"
#include "nsCharSeparatedTokenizer.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif
#ifdef XP_WIN
#  include "WinUtils.h"
#endif
#ifdef MOZ_WIDGET_GTK
#  include "mozilla/WidgetUtilsGtk.h"
#endif

#define INTL_SYSTEM_LOCALES_CHANGED "intl:system-locales-changed"

#define ACCEPT_LANGUAGES_PREF "intl.accept_languages"
#define FONT_LANGUAGE_GROUP_PREF "font.language.group"
#define URL_FIXUP_SUFFIX_PREF "browser.fixup.alternate.suffix"

#define PSEUDO_LOCALE_PREF "intl.l10n.pseudo"
#define REQUESTED_LOCALES_PREF "intl.locale.requested"
#define WEB_EXPOSED_LOCALES_PREF "intl.locale.privacy.web_exposed"

static const char* kObservedPrefs[] = {REQUESTED_LOCALES_PREF,
                                       WEB_EXPOSED_LOCALES_PREF,
                                       PSEUDO_LOCALE_PREF, nullptr};

using namespace mozilla::intl::ffi;
using namespace mozilla::intl;
using namespace mozilla;

NS_IMPL_ISUPPORTS(LocaleService, mozILocaleService, nsIObserver,
                  nsISupportsWeakReference)

mozilla::StaticRefPtr<LocaleService> LocaleService::sInstance;

/**
 * This function splits an input string by `,` delimiter, sanitizes the result
 * language tags and returns them to the caller.
 */
static void SplitLocaleListStringIntoArray(nsACString& str,
                                           nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_locale_list_nonempty(static_cast<uint64_t>(str.Length())) != 0u) {
#else
  if (str.Length() > 0) {
#endif
    for (const nsACString& part : str.Split(',')) {
      nsAutoCString locale(part);
      if (LocaleService::CanonicalizeLanguageId(locale)) {
        if (!aRetVal.Contains(locale)) {
          aRetVal.AppendElement(locale);
        }
      }
    }
  }
}

static void ReadRequestedLocales(nsTArray<nsCString>& aRetVal) {
  nsAutoCString str;
  nsresult rv = Preferences::GetCString(REQUESTED_LOCALES_PREF, str);
  // isRepack means this is a version of Firefox specifically
  // built for one language.
  const bool isRepack =
#ifdef XP_WIN
      !mozilla::widget::WinUtils::HasPackageIdentity();
#elif defined(MOZ_WIDGET_GTK)
      !widget::IsRunningUnderSnap();
#else
      true;
#endif

  // We handle four scenarios here:
  //
  // 1) The pref is not set - use default locale
  // 2) The pref is not set and we're a packaged app - use OS locales
  // 3) The pref is set to "" - use OS locales
  // 4) The pref is set to a value - parse the locale list and use it
  if (NS_SUCCEEDED(rv)) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_loc2_is_empty_str(static_cast<uint32_t>(str.Length())) != 0u) {
#else
    if (str.Length() == 0) {
#endif
      // Case 3
      OSPreferences::GetInstance()->GetSystemLocales(aRetVal);
    } else {
      // Case 4
      SplitLocaleListStringIntoArray(str, aRetVal);
    }
  }

  // This will happen when either the pref is not set,
  // or parsing of the pref didn't produce any usable
  // result.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_is_avail_empty(aRetVal.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (aRetVal.IsEmpty()) {
#endif
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ls2_is_repack(isRepack ? 1u : 0u) != 0u) {
#else
    if (isRepack) {
#endif
      // Case 1
      nsAutoCString defaultLocale;
      LocaleService::GetInstance()->GetDefaultLocale(defaultLocale);
      aRetVal.AppendElement(defaultLocale);
    } else {
      // Case 2
      OSPreferences::GetInstance()->GetSystemLocales(aRetVal);
    }
  }
}

static void ReadWebExposedLocales(nsTArray<nsCString>& aRetVal) {
  nsAutoCString str;
  nsresult rv = Preferences::GetCString(WEB_EXPOSED_LOCALES_PREF, str);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls2_pref_empty_or_fail(static_cast<uint32_t>(rv),
                                      str.Length()) != 0u) {
#else
  if (NS_WARN_IF(NS_FAILED(rv)) || str.Length() == 0) {
#endif
    return;
  }

  SplitLocaleListStringIntoArray(str, aRetVal);
}

LocaleService::LocaleService(bool aIsServer) : mIsServer(aIsServer) {}

/**
 * This function performs the actual language negotiation for the API.
 *
 * Currently it collects the locale ID used by nsChromeRegistry and
 * adds hardcoded default locale as a fallback.
 */
void LocaleService::NegotiateAppLocales(nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls2_is_server(mIsServer ? 1u : 0u) != 0u) {
#else
  if (mIsServer) {
#endif
    nsAutoCString defaultLocale;
    AutoTArray<nsCString, 100> availableLocales;
    AutoTArray<nsCString, 10> requestedLocales;
    GetDefaultLocale(defaultLocale);
    GetAvailableLocales(availableLocales);
    GetRequestedLocales(requestedLocales);

    NegotiateLanguages(requestedLocales, availableLocales, defaultLocale,
                       kLangNegStrategyFiltering, aRetVal);
  }

  nsAutoCString lastFallbackLocale;
  GetLastFallbackLocale(lastFallbackLocale);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls2_need_fallback(
          aRetVal.Contains(lastFallbackLocale) ? 1u : 0u) != 0u) {
#else
  if (!aRetVal.Contains(lastFallbackLocale)) {
#endif
    // This part is used in one of the two scenarios:
    //
    // a) We're in a client mode, and no locale has been set yet,
    //    so we need to return last fallback locale temporarily.
    // b) We're in a server mode, and the last fallback locale was excluded
    //    when negotiating against the requested locales.
    //    Since we currently package it as a last fallback at build
    //    time, we should also add it at the end of the list at
    //    runtime.
    aRetVal.AppendElement(lastFallbackLocale);
  }
}

LocaleService* LocaleService::GetInstance() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls2_need_create_inst(sInstance ? 1u : 0u) != 0u) {
    sInstance = new LocaleService(XRE_IsParentProcess());

    if (fb_xpcom_ls2_is_server_inst(sInstance->IsServer() ? 1u : 0u) != 0u) {
      // We're going to observe for requested languages changes which come
      // from prefs.
      DebugOnly<nsresult> rv =
          Preferences::AddWeakObservers(sInstance, kObservedPrefs);
      MOZ_ASSERT(NS_SUCCEEDED(rv), "Adding observers failed.");

      nsCOMPtr<nsIObserverService> obs =
          mozilla::services::GetObserverService();
      if (fb_xpcom_ls2_has_obs_srv(obs ? 1u : 0u) != 0u) {
        obs->AddObserver(sInstance, INTL_SYSTEM_LOCALES_CHANGED, true);
        obs->AddObserver(sInstance, NS_XPCOM_SHUTDOWN_OBSERVER_ID, true);
      }
    }
#else
  if (!sInstance) {
    sInstance = new LocaleService(XRE_IsParentProcess());

    if (sInstance->IsServer()) {
      // We're going to observe for requested languages changes which come
      // from prefs.
      DebugOnly<nsresult> rv =
          Preferences::AddWeakObservers(sInstance, kObservedPrefs);
      MOZ_ASSERT(NS_SUCCEEDED(rv), "Adding observers failed.");

      nsCOMPtr<nsIObserverService> obs =
          mozilla::services::GetObserverService();
      if (obs) {
        obs->AddObserver(sInstance, INTL_SYSTEM_LOCALES_CHANGED, true);
        obs->AddObserver(sInstance, NS_XPCOM_SHUTDOWN_OBSERVER_ID, true);
      }
    }
#endif
    // DOM might use ICUUtils and LocaleService during UnbindFromTree by
    // final cycle collection.
    ClearOnShutdown(&sInstance, ShutdownPhase::CCPostLastCycleCollection);
  }
  return sInstance;
}

static void NotifyAppLocaleChanged() {
  nsCOMPtr<nsIObserverService> obs = mozilla::services::GetObserverService();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_has_obs(obs ? 1u : 0u) != 0u) {
#else
  if (obs) {
#endif
    obs->NotifyObservers(nullptr, "intl:app-locales-changed", nullptr);
  }
  // The locale in AppDateTimeFormat is cached statically.
  AppDateTimeFormat::ClearLocaleCache();
}

void LocaleService::RemoveObservers() {
  if (mIsServer) {
    Preferences::RemoveObservers(this, kObservedPrefs);

    nsCOMPtr<nsIObserverService> obs = mozilla::services::GetObserverService();
    if (obs) {
      obs->RemoveObserver(this, INTL_SYSTEM_LOCALES_CHANGED);
      obs->RemoveObserver(this, NS_XPCOM_SHUTDOWN_OBSERVER_ID);
    }
  }
}

void LocaleService::AssignAppLocales(const nsTArray<nsCString>& aAppLocales) {
  MOZ_ASSERT(!mIsServer,
             "This should only be called for LocaleService in client mode.");

  mAppLocales = aAppLocales.Clone();
  NotifyAppLocaleChanged();
}

void LocaleService::AssignRequestedLocales(
    const nsTArray<nsCString>& aRequestedLocales) {
  MOZ_ASSERT(!mIsServer,
             "This should only be called for LocaleService in client mode.");

  mRequestedLocales = aRequestedLocales.Clone();
  nsCOMPtr<nsIObserverService> obs = mozilla::services::GetObserverService();
  if (obs) {
    obs->NotifyObservers(nullptr, "intl:requested-locales-changed", nullptr);
  }
}

void LocaleService::RequestedLocalesChanged() {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");

  nsTArray<nsCString> newLocales;
  ReadRequestedLocales(newLocales);

  if (mRequestedLocales != newLocales) {
    mRequestedLocales = std::move(newLocales);
    nsCOMPtr<nsIObserverService> obs = mozilla::services::GetObserverService();
    if (obs) {
      obs->NotifyObservers(nullptr, "intl:requested-locales-changed", nullptr);
    }
    LocalesChanged();
  }
}

void LocaleService::WebExposedLocalesChanged() {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");

  nsTArray<nsCString> newLocales;
  ReadWebExposedLocales(newLocales);
  if (mWebExposedLocales != newLocales) {
    mWebExposedLocales = std::move(newLocales);
  }
}

void LocaleService::LocalesChanged() {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");

  // if mAppLocales has not been initialized yet, just return
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_is_app_empty(mAppLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mAppLocales.IsEmpty()) {
#endif
    return;
  }

  nsTArray<nsCString> newLocales;
  NegotiateAppLocales(newLocales);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls2_locales_differ(mAppLocales == newLocales ? 1u : 0u) != 0u) {
#else
  if (mAppLocales != newLocales) {
#endif
    mAppLocales = std::move(newLocales);
    NotifyAppLocaleChanged();
  }
}

bool LocaleService::IsLocaleRTL(const nsACString& aLocale) {
  return unic_langid_is_rtl(&aLocale);
}

bool LocaleService::IsAppLocaleRTL() {
  // Next, check if there is a pseudo locale `bidi` set.
  nsAutoCString pseudoLocale;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls2_pref_ok(
          static_cast<uint32_t>(
              Preferences::GetCString("intl.l10n.pseudo", pseudoLocale))) != 0u) {
    if (fb_xpcom_ls2_is_pseudo_bidi(
            pseudoLocale.EqualsLiteral("bidi") ? 1u : 0u) != 0u) {
      return true;
    }
    if (fb_xpcom_ls2_is_pseudo_accented(
            pseudoLocale.EqualsLiteral("accented") ? 1u : 0u) != 0u) {
      return false;
    }
  }
#else
  if (NS_SUCCEEDED(Preferences::GetCString("intl.l10n.pseudo", pseudoLocale))) {
    if (pseudoLocale.EqualsLiteral("bidi")) {
      return true;
    }
    if (pseudoLocale.EqualsLiteral("accented")) {
      return false;
    }
  }
#endif

  nsAutoCString locale;
  GetAppLocale(locale);
  return IsLocaleRTL(locale);
}

NS_IMETHODIMP
LocaleService::Observe(nsISupports* aSubject, const char* aTopic,
                       const char16_t* aData) {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");

  if (!strcmp(aTopic, INTL_SYSTEM_LOCALES_CHANGED)) {
    RequestedLocalesChanged();
    WebExposedLocalesChanged();
  } else if (!strcmp(aTopic, NS_XPCOM_SHUTDOWN_OBSERVER_ID)) {
    RemoveObservers();
  } else {
    NS_ConvertUTF16toUTF8 pref(aData);
    // At the moment the only thing we're observing are settings indicating
    // user requested locales.
    if (pref.EqualsLiteral(REQUESTED_LOCALES_PREF)) {
      RequestedLocalesChanged();
    } else if (pref.EqualsLiteral(WEB_EXPOSED_LOCALES_PREF)) {
      WebExposedLocalesChanged();
    } else if (pref.EqualsLiteral(PSEUDO_LOCALE_PREF)) {
      NotifyAppLocaleChanged();
    }
  }

  return NS_OK;
}

bool LocaleService::LanguagesMatch(const nsACString& aRequested,
                                   const nsACString& aAvailable) {
  Locale requested;
  auto requestedResult = LocaleParser::TryParse(aRequested, requested);
  Locale available;
  auto availableResult = LocaleParser::TryParse(aAvailable, available);

  if (requestedResult.isErr() || availableResult.isErr()) {
    return false;
  }

  if (requested.Canonicalize().isErr() || available.Canonicalize().isErr()) {
    return false;
  }

  return requested.Language().Span() == available.Language().Span();
}

bool LocaleService::IsServer() { return mIsServer; }

static bool GetGREFileContents(const char* aFilePath, nsCString* aOutString) {
  // Look for the requested file in omnijar.
  RefPtr<nsZipArchive> zip = Omnijar::GetReader(Omnijar::GRE);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_has_zip(zip ? 1u : 0u) != 0u) {
#else
  if (zip) {
#endif
    nsZipItemPtr<char> item(zip, nsDependentCString(aFilePath));
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_loc2_has_zip_item(item ? 1u : 0u) == 0u) {
#else
    if (!item) {
#endif
      return false;
    }
    aOutString->Assign(item.Buffer(), item.Length());
    return true;
  }

  // If we didn't have an omnijar (i.e. we're running a non-packaged
  // build), then look in the GRE directory.
  nsCOMPtr<nsIFile> path;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_path_failed(static_cast<uint32_t>(nsDirectoryService::gService->Get(
          NS_GRE_DIR, NS_GET_IID(nsIFile), getter_AddRefs(path)))) != 0u) {
#else
  if (NS_FAILED(nsDirectoryService::gService->Get(
          NS_GRE_DIR, NS_GET_IID(nsIFile), getter_AddRefs(path)))) {
#endif
    return false;
  }

  path->AppendRelativeNativePath(nsDependentCString(aFilePath));
  bool result;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_not_readable_file(
          NS_SUCCEEDED(path->IsFile(&result)) ? 1u : 0u, result ? 1u : 0u) !=
          0u ||
      fb_xpcom_ls3_not_readable_file(
          NS_SUCCEEDED(path->IsReadable(&result)) ? 1u : 0u, result ? 1u : 0u) !=
          0u) {
#else
  if (NS_FAILED(path->IsFile(&result)) || !result ||
      NS_FAILED(path->IsReadable(&result)) || !result) {
#endif
    return false;
  }

  // This is a small file, only used once, so it's not worth doing some fancy
  // off-main-thread file I/O or whatever. Just read it.
  FILE* fp;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_open_fp_failed(
          NS_SUCCEEDED(path->OpenANSIFileDesc("r", &fp)) ? 1u : 0u,
          fp ? 1u : 0u) != 0u) {
#else
  if (NS_FAILED(path->OpenANSIFileDesc("r", &fp)) || !fp) {
#endif
    return false;
  }

  fseek(fp, 0, SEEK_END);
  long len = ftell(fp);
  rewind(fp);
  aOutString->SetLength(len);
  size_t cc = fread(aOutString->BeginWriting(), 1, len, fp);

  fclose(fp);

#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_loc2_read_exact(static_cast<uint64_t>(cc),
                                  static_cast<int64_t>(len)) != 0u;
#else
  return cc == size_t(len);
#endif
}

void LocaleService::InitPackagedLocales() {
  MOZ_ASSERT(mPackagedLocales.IsEmpty());

  nsAutoCString localesString;
  if (GetGREFileContents("res/multilocale.txt", &localesString)) {
    localesString.Trim(" \t\n\r");
    // This should never be empty in a correctly-built product.
#ifdef MOZ_FIREBLOOD_GECKO
    MOZ_ASSERT(
        fb_xpcom_ls3_locales_not_empty(localesString.IsEmpty() ? 1u : 0u) !=
        0u);
#else
    MOZ_ASSERT(!localesString.IsEmpty());
#endif
    SplitLocaleListStringIntoArray(localesString, mPackagedLocales);
  }

  // Last resort in case of broken build
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_packaged_empty(mPackagedLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mPackagedLocales.IsEmpty()) {
#endif
    nsAutoCString defaultLocale;
    GetDefaultLocale(defaultLocale);
    mPackagedLocales.AppendElement(defaultLocale);
  }
}

/**
 * mozILocaleService methods
 */

NS_IMETHODIMP
LocaleService::GetDefaultLocale(nsACString& aRetVal) {
  // We don't allow this to change during a session (it's set at build/package
  // time), so we cache the result the first time we're called.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_is_def_empty(mDefaultLocale.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mDefaultLocale.IsEmpty()) {
#endif
    nsAutoCString locale;
    // Try to get the package locale from default.locale in omnijar. If the
    // default.locale file is not found, item.len will remain 0 and we'll
    // just use our hard-coded default below.
    GetGREFileContents("default.locale", &locale);
    locale.Trim(" \t\n\r");
#ifdef MOZ_UPDATER
    // This should never be empty.
    MOZ_ASSERT(!locale.IsEmpty());
#endif
    if (CanonicalizeLanguageId(locale)) {
      mDefaultLocale.Assign(locale);
    }

    // Hard-coded fallback to allow us to survive even if default.locale was
    // missing/broken in some way.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ls3_def_still_empty(mDefaultLocale.IsEmpty() ? 1u : 0u) !=
        0u) {
#else
    if (mDefaultLocale.IsEmpty()) {
#endif
      GetLastFallbackLocale(mDefaultLocale);
    }
  }

  aRetVal = mDefaultLocale;
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetLastFallbackLocale(nsACString& aRetVal) {
  aRetVal.AssignLiteral("en-US");
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetAppLocales(nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_app_locales_empty(mAppLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mAppLocales.IsEmpty()) {
#endif
    NegotiateAppLocales(mAppLocales);
  }
  aRetVal = mAppLocales.Clone();

  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetAppLocale(nsACString& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_app_locales_empty(mAppLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mAppLocales.IsEmpty()) {
#endif
    NegotiateAppLocales(mAppLocales);
  }
  aRetVal = mAppLocales[0];
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetRegionalPrefsLocale(nsACString& aRetVal) {
  bool useOSLocales =
      Preferences::GetBool("intl.regional_prefs.use_os_locales", false);
  AutoTArray<nsCString, 10> osLocales;

  // If the user specified that they want to use OS Regional Preferences
  // locales, try to retrieve them and use.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_use_os_locales(useOSLocales ? 1u : 0u) != 0u) {
    if (fb_xpcom_ls3_rv_succeeded(static_cast<uint32_t>(
            OSPreferences::GetInstance()->GetRegionalPrefsLocales(
                osLocales))) != 0u) {
#else
  if (useOSLocales) {
    if (NS_SUCCEEDED(
            OSPreferences::GetInstance()->GetRegionalPrefsLocales(osLocales))) {
#endif
      aRetVal = osLocales[0];
      return NS_OK;
    }

    // If we fail to retrieve them, return the app locales.
    GetAppLocale(aRetVal);
    return NS_OK;
  }

  // Otherwise, fetch OS Regional Preferences locales and compare the first one
  // to the app locale. If the language subtag matches, we can safely use
  // the OS Regional Preferences locale.
  //
  // This facilitates scenarios such as Firefox in "en-US" and User sets
  // regional prefs to "en-GB".
  nsAutoCString appLocale;
  GetAppLocale(appLocale);

#ifdef MOZ_FIREBLOOD_GECKO
  bool gotOs = NS_SUCCEEDED(
      OSPreferences::GetInstance()->GetRegionalPrefsLocales(osLocales));
  if (fb_xpcom_ls3_lang_match_ok(
          gotOs ? 1u : 0u,
          (gotOs && LocaleService::LanguagesMatch(appLocale, osLocales[0]))
              ? 1u
              : 0u) != 0u) {
#else
  if (NS_SUCCEEDED(
          OSPreferences::GetInstance()->GetRegionalPrefsLocales(osLocales)) &&
      LocaleService::LanguagesMatch(appLocale, osLocales[0])) {
#endif
    aRetVal = osLocales[0];
    return NS_OK;
  }

  // Otherwise use the app locale.
  aRetVal = appLocale;
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetWebExposedLocales(nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_should_spoof_rfp(
          nsContentUtils::ShouldResistFingerprinting("No context",
                                                     RFPTarget::JSLocale)
              ? 1u
              : 0u) != 0u) {
#else
  if (nsContentUtils::ShouldResistFingerprinting("No context",
                                                 RFPTarget::JSLocale)) {
#endif
    aRetVal = nsTArray<nsCString>({nsRFPService::GetSpoofedJSLocale()});
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls3_has_web_exposed(mWebExposedLocales.IsEmpty() ? 1u : 0u) !=
      0u) {
#else
  if (!mWebExposedLocales.IsEmpty()) {
#endif
    aRetVal = mWebExposedLocales.Clone();
    return NS_OK;
  }

  AutoTArray<nsCString, 10> appLocales;
  GetAppLocales(appLocales);

  nsAutoCString regionalPrefsLocale;
  GetRegionalPrefsLocale(regionalPrefsLocale);

  if (!regionalPrefsLocale.Equals(appLocales[0])) {
    aRetVal.AppendElement(regionalPrefsLocale);
  }
  for (auto& appLocale : appLocales) {
    if (!aRetVal.Contains(appLocale)) {
      nsAutoCString locale(appLocale);
      aRetVal.AppendElement(locale);
    }
  }
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::NegotiateLanguages(const nsTArray<nsCString>& aRequested,
                                  const nsTArray<nsCString>& aAvailable,
                                  const nsACString& aDefaultLocale,
                                  int32_t aStrategy,
                                  nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_xpcom_langneg_strategy_valid(aStrategy)) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  if (aStrategy < 0 || aStrategy > 2) {
    return NS_ERROR_INVALID_ARG;
  }
#endif

#ifdef DEBUG
  Locale parsedLocale;
  auto result = LocaleParser::TryParse(aDefaultLocale, parsedLocale);

  MOZ_ASSERT(
      aDefaultLocale.IsEmpty() || result.isOk(),
      "If specified, default locale must be a well-formed BCP47 language tag.");
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_lookup_empty_def(aStrategy, kLangNegStrategyLookup,
                                       aDefaultLocale.IsEmpty() ? 1u : 0u) !=
      0u) {
#else
  if (aStrategy == kLangNegStrategyLookup && aDefaultLocale.IsEmpty()) {
#endif
    NS_WARNING(
        "Default locale should be specified when using lookup strategy.");
  }

  NegotiationStrategy strategy;
  switch (aStrategy) {
    case kLangNegStrategyFiltering:
      strategy = NegotiationStrategy::Filtering;
      break;
    case kLangNegStrategyMatching:
      strategy = NegotiationStrategy::Matching;
      break;
    case kLangNegStrategyLookup:
      strategy = NegotiationStrategy::Lookup;
      break;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_can_use_fb_langneg(
          static_cast<uint64_t>(aRequested.Length()),
          static_cast<uint64_t>(aAvailable.Length())) != 0u) {
    nsAutoCString fbReq, fbAvail;
    for (size_t i = 0; i < aRequested.Length(); i++) {
      if (fb_xpcom_ls4_need_sep(static_cast<uint64_t>(i)) != 0u) {
        fbReq.Append(',');
      }
      fbReq.Append(aRequested[i]);
    }
    for (size_t i = 0; i < aAvailable.Length(); i++) {
      if (fb_xpcom_ls4_need_sep(static_cast<uint64_t>(i)) != 0u) {
        fbAvail.Append(',');
      }
      fbAvail.Append(aAvailable[i]);
    }
    uint8_t fbOut[4096];
    uint64_t fbOutLen = 0;
    if (fb_langneg_negotiate(
            reinterpret_cast<const uint8_t*>(fbReq.BeginReading()),
            static_cast<uint64_t>(fbReq.Length()),
            reinterpret_cast<const uint8_t*>(fbAvail.BeginReading()),
            static_cast<uint64_t>(fbAvail.Length()),
            reinterpret_cast<const uint8_t*>(aDefaultLocale.BeginReading()),
            static_cast<uint64_t>(aDefaultLocale.Length()), aStrategy, fbOut,
            sizeof(fbOut), &fbOutLen) == 1) {
      aRetVal.Clear();
      nsDependentCSubstring outSub(reinterpret_cast<const char*>(fbOut),
                                   static_cast<size_t>(fbOutLen));
      for (const nsACString& tok :
           nsCCharSeparatedTokenizer(outSub, ',').ToRange()) {
        if (fb_xpcom_ls4_is_non_empty(tok.IsEmpty() ? 1u : 0u) != 0u) {
          aRetVal.AppendElement(nsCString(tok));
        }
      }
      return NS_OK;
    }
  }
#endif
  fluent_langneg_negotiate_languages(&aRequested, &aAvailable, &aDefaultLocale,
                                     strategy, &aRetVal);

  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetRequestedLocales(nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_req_empty(mRequestedLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mRequestedLocales.IsEmpty()) {
#endif
    ReadRequestedLocales(mRequestedLocales);
  }

  aRetVal = mRequestedLocales.Clone();
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetRequestedLocale(nsACString& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_is_req_empty(mRequestedLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mRequestedLocales.IsEmpty()) {
#endif
    ReadRequestedLocales(mRequestedLocales);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_loc2_has_req(
          static_cast<uint32_t>(mRequestedLocales.Length())) != 0u) {
#else
  if (mRequestedLocales.Length() > 0) {
#endif
    aRetVal = mRequestedLocales[0];
  }

  return NS_OK;
}

NS_IMETHODIMP
LocaleService::SetRequestedLocales(const nsTArray<nsCString>& aRequested) {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_server(mIsServer ? 1u : 0u) == 0u) {
#else
  if (!mIsServer) {
#endif
    return NS_ERROR_UNEXPECTED;
  }

  nsAutoCString str;

  for (auto& req : aRequested) {
    nsAutoCString locale(req);
#ifdef MOZ_FIREBLOOD_GECKO
    uint8_t fbCanonBuf[128];
    uint64_t fbCanonLen = 0;
    bool fbOk = !locale.IsEmpty() && locale.Length() <= sizeof(fbCanonBuf) &&
                fb_oxilang_normalize(
                    reinterpret_cast<const uint8_t*>(locale.BeginReading()),
                    locale.Length(), fbCanonBuf, sizeof(fbCanonBuf),
                    &fbCanonLen) == 1 &&
                fb_xpcom_ls4_is_canon_len_ok(
                    fbCanonLen, static_cast<uint64_t>(sizeof(fbCanonBuf))) !=
                    0u;
    if (!fbOk) {
      fbOk = !locale.IsEmpty() && locale.Length() <= sizeof(fbCanonBuf) &&
             fb_langid_canonicalize(
                 reinterpret_cast<const uint8_t*>(locale.BeginReading()),
                 locale.Length(), fbCanonBuf, sizeof(fbCanonBuf),
                 &fbCanonLen) == 0 &&
             fb_xpcom_ls4_is_canon_len_ok(
                 fbCanonLen, static_cast<uint64_t>(sizeof(fbCanonBuf))) != 0u;
    }
    if (fbOk) {
      locale.Assign(reinterpret_cast<const char*>(fbCanonBuf),
                    static_cast<uint32_t>(fbCanonLen));
    } else if (!CanonicalizeLanguageId(locale)) {
      NS_ERROR("Invalid language tag provided to SetRequestedLocales!");
      return NS_ERROR_INVALID_ARG;
    }
#else
    if (!CanonicalizeLanguageId(locale)) {
      NS_ERROR("Invalid language tag provided to SetRequestedLocales!");
      return NS_ERROR_INVALID_ARG;
    }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ls4_need_comma(str.IsEmpty() ? 1u : 0u) != 0u) {
#else
    if (!str.IsEmpty()) {
#endif
      str.AppendLiteral(",");
    }
    str.Append(locale);
  }
  Preferences::SetCString(REQUESTED_LOCALES_PREF, str);

  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetAvailableLocales(nsTArray<nsCString>& aRetVal) {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");
  if (!mIsServer) {
    return NS_ERROR_UNEXPECTED;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_avail_empty(mAvailableLocales.IsEmpty() ? 1u : 0u) !=
      0u) {
#else
  if (mAvailableLocales.IsEmpty()) {
#endif
    // If there are no available locales set, it means that L10nRegistry
    // did not register its locale pool yet. The best course of action
    // is to use packaged locales until that happens.
    GetPackagedLocales(mAvailableLocales);
  }

  aRetVal = mAvailableLocales.Clone();
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetIsAppLocaleRTL(bool* aRetVal) {
  (*aRetVal) = IsAppLocaleRTL();
  return NS_OK;
}

static bool OverrideEnabled(const nsACString& aOverridePref) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_ls4_override_enabled(
             aOverridePref.IsEmpty() ? 1u : 0u,
             (!aOverridePref.IsEmpty() &&
              Preferences::GetBool(PromiseFlatCString(aOverridePref).get(),
                                   false))
                 ? 1u
                 : 0u) != 0u;
#else
  return !aOverridePref.IsEmpty() &&
         Preferences::GetBool(PromiseFlatCString(aOverridePref).get(), false);
#endif
}

NS_IMETHODIMP
LocaleService::IsLocalizedEnough(const nsACString& aFtlPath,
                                 const nsACString& aOverridePref,
                                 double aMinCoverage, bool* aRetVal) {
  if (OverrideEnabled(aOverridePref)) {
    *aRetVal = true;
    return NS_OK;
  }

  float coverage = 1.0f;
  ffi::l10nregistry_get_coverage(&aFtlPath, &coverage);
#ifdef MOZ_FIREBLOOD_GECKO
  *aRetVal =
      fb_xpcom_ls4_coverage_ok(static_cast<double>(coverage), aMinCoverage) !=
      0u;
#else
  *aRetVal = static_cast<double>(coverage) >= aMinCoverage;
#endif
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::AreMessagesLocalized(const nsACString& aFtlPath,
                                    const nsTArray<nsCString>& aRequiredIds,
                                    const nsACString& aOverridePref,
                                    bool* aRetVal) {
  if (OverrideEnabled(aOverridePref)) {
    *aRetVal = true;
    return NS_OK;
  }

  *aRetVal = ffi::l10nregistry_are_messages_localized(&aFtlPath, &aRequiredIds);
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::SetAvailableLocales(const nsTArray<nsCString>& aAvailable) {
  MOZ_ASSERT(mIsServer, "This should only be called in the server mode.");
  if (!mIsServer) {
    return NS_ERROR_UNEXPECTED;
  }

  nsTArray<nsCString> newLocales;

  for (auto& avail : aAvailable) {
    nsAutoCString locale(avail);
    if (!CanonicalizeLanguageId(locale)) {
      NS_ERROR("Invalid language tag provided to SetAvailableLocales!");
      return NS_ERROR_INVALID_ARG;
    }
    newLocales.AppendElement(locale);
  }

  if (newLocales != mAvailableLocales) {
    mAvailableLocales = std::move(newLocales);
    LocalesChanged();
  }

  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetPackagedLocales(nsTArray<nsCString>& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_packaged_empty(mPackagedLocales.IsEmpty() ? 1u : 0u) !=
      0u) {
#else
  if (mPackagedLocales.IsEmpty()) {
#endif
    InitPackagedLocales();
  }
  aRetVal = mPackagedLocales.Clone();
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetEllipsis(nsAString& aRetVal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_app_empty(mAppLocales.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (mAppLocales.IsEmpty()) {
#endif
    NegotiateAppLocales(mAppLocales);
  }
  ffi::locale_service_ellipsis(&mAppLocales[0], &aRetVal);
  return NS_OK;
}

bool LocaleService::AlwaysAppendAccesskeys() {
  if (mAppLocales.IsEmpty()) {
    NegotiateAppLocales(mAppLocales);
  }
  return ffi::locale_service_always_append_accesskeys(&mAppLocales[0]);
}

bool LocaleService::InsertSeparatorBeforeAccesskeys() {
  if (mAppLocales.IsEmpty()) {
    NegotiateAppLocales(mAppLocales);
  }
  return ffi::locale_service_insert_separator_before_accesskeys(
      &mAppLocales[0]);
}

NS_IMETHODIMP
LocaleService::GetAlwaysAppendAccesskeys(bool* aRetVal) {
  (*aRetVal) = AlwaysAppendAccesskeys();
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetInsertSeparatorBeforeAccesskeys(bool* aRetVal) {
  (*aRetVal) = InsertSeparatorBeforeAccesskeys();
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetAcceptLanguages(nsTArray<nsCString>& aRetVal) {
  nsAutoCString acceptLang;

  // if there is a user (or locked) value, use it
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_has_pref_override(
          Preferences::HasUserValue(ACCEPT_LANGUAGES_PREF) ? 1u : 0u,
          Preferences::IsLocked(ACCEPT_LANGUAGES_PREF) ? 1u : 0u) != 0u) {
#else
  if (Preferences::HasUserValue(ACCEPT_LANGUAGES_PREF) ||
      Preferences::IsLocked(ACCEPT_LANGUAGES_PREF)) {
#endif
    Preferences::GetCString(ACCEPT_LANGUAGES_PREF, acceptLang);
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_accept_empty(acceptLang.IsEmpty() ? 1u : 0u) == 0u) {
#else
  if (!acceptLang.IsEmpty()) {
#endif
    for (const nsACString& part :
         nsCCharSeparatedTokenizer(acceptLang, ',').ToRange()) {
      nsAutoCString locale(part);

      // Trim any quality values, if the pref has been set with a full
      // Accept-Language header value.
      int32_t qualityStart = locale.FindChar(';');
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_locale_quality_pos(qualityStart)) {
#else
      if (qualityStart > 0) {
#endif
        locale.Truncate(qualityStart);
        locale.Trim(" \t", false, true);
      }

      if (LocaleService::CanonicalizeLanguageId(locale)) {
        aRetVal.AppendElement(locale);
      }
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ls4_is_retval_empty(aRetVal.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (aRetVal.IsEmpty()) {
#endif
    // if we need to fetch the default value, do that instead
    if (mAppLocales.IsEmpty()) {
      NegotiateAppLocales(mAppLocales);
    }
    ffi::locale_service_default_accept_languages(&mAppLocales[0], &acceptLang);
    for (const nsACString& locale : acceptLang.Split(',')) {
      aRetVal.AppendElement(locale);
    }
  }

  MOZ_ASSERT(!aRetVal.IsEmpty(),
             "The accept-languages value should never be empty.");
  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetFontLanguageGroup(nsACString& aRetVal) {
  // if there is a user (or locked) value, use it
  if (Preferences::HasUserValue(FONT_LANGUAGE_GROUP_PREF) ||
      Preferences::IsLocked(FONT_LANGUAGE_GROUP_PREF)) {
    nsresult rv = Preferences::GetCString(FONT_LANGUAGE_GROUP_PREF, aRetVal);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_ls4_rv_ok(static_cast<uint32_t>(rv)) != 0u) {
#else
    if (NS_SUCCEEDED(rv)) {
#endif
      return NS_OK;
    }
  }

  // if we need to fetch the default value, do that instead
  if (mAppLocales.IsEmpty()) {
    NegotiateAppLocales(mAppLocales);
  }
  ffi::locale_service_default_font_language_group(&mAppLocales[0], &aRetVal);

  return NS_OK;
}

NS_IMETHODIMP
LocaleService::GetUrlFixupSuffix(nsACString& aRetVal) {
  // if there is a user (or locked) value, use it
  if (Preferences::HasUserValue(URL_FIXUP_SUFFIX_PREF) ||
      Preferences::IsLocked(URL_FIXUP_SUFFIX_PREF)) {
    nsresult rv = Preferences::GetCString(URL_FIXUP_SUFFIX_PREF, aRetVal);
    if (NS_SUCCEEDED(rv)) {
      return NS_OK;
    }
  }

  // if we need to fetch the default value, do that instead
  if (mAppLocales.IsEmpty()) {
    NegotiateAppLocales(mAppLocales);
  }
  ffi::locale_service_default_url_fixup_suffix(&mAppLocales[0], &aRetVal);

  return NS_OK;
}

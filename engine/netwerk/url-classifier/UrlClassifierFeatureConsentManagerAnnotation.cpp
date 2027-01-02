/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "UrlClassifierFeatureConsentManagerAnnotation.h"

#include "Classifier.h"
#include "mozilla/Logging.h"
#include "mozilla/ScopedPrefs.h"
#include "mozilla/StaticPrefs_privacy.h"
#include "mozilla/StaticPtr.h"
#include "mozilla/net/ChannelClassifierUtils.h"
#include "mozilla/net/UrlClassifierCommon.h"
#include "nsContentUtils.h"
#include "nsIChannel.h"
#include "nsIClassifiedChannel.h"
#include "nsILoadInfo.h"
#include "nsIWebProgressListener.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace net {

namespace {

#define CONSENTMANAGER_ANNOTATION_FEATURE_NAME "consentmanager-annotation"

#define URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_BLOCKLIST \
  "urlclassifier.features.consentmanager.annotate.blocklistTables"
#define URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_BLOCKLIST_TEST_ENTRIES \
  "urlclassifier.features.consentmanager.annotate.blocklistHosts"
#define URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_ENTITYLIST \
  "urlclassifier.features.consentmanager.annotate.allowlistTables"
#define URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_ENTITYLIST_TEST_ENTRIES \
  "urlclassifier.features.consentmanager.annotate.allowlistHosts"
#define URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_EXCEPTION_URLS \
  "urlclassifier.features.consentmanager.annotate.skipURLs"
#define TABLE_CONSENTMANAGER_ANNOTATION_BLOCKLIST_PREF \
  "consentmanager-annotate-blocklist-pref"
#define TABLE_CONSENTMANAGER_ANNOTATION_ENTITYLIST_PREF \
  "consentmanager-annotate-allowlist-pref"

static StaticRefPtr<UrlClassifierFeatureConsentManagerAnnotation>
    gFeatureConsentManagerAnnotation;

}  // namespace

UrlClassifierFeatureConsentManagerAnnotation::
    UrlClassifierFeatureConsentManagerAnnotation()
    : UrlClassifierFeatureAntiTrackingBase(
          nsLiteralCString(CONSENTMANAGER_ANNOTATION_FEATURE_NAME),
          nsLiteralCString(URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_BLOCKLIST),
          nsLiteralCString(URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_ENTITYLIST),
          nsLiteralCString(
              URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_BLOCKLIST_TEST_ENTRIES),
          nsLiteralCString(
              URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_ENTITYLIST_TEST_ENTRIES),
          nsLiteralCString(TABLE_CONSENTMANAGER_ANNOTATION_BLOCKLIST_PREF),
          nsLiteralCString(TABLE_CONSENTMANAGER_ANNOTATION_ENTITYLIST_PREF),
          nsLiteralCString(
              URLCLASSIFIER_CONSENTMANAGER_ANNOTATION_EXCEPTION_URLS)) {}

/* static */ const char* UrlClassifierFeatureConsentManagerAnnotation::Name() {
  return CONSENTMANAGER_ANNOTATION_FEATURE_NAME;
}

/* static */
void UrlClassifierFeatureConsentManagerAnnotation::MaybeInitialize() {
  MOZ_ASSERT(XRE_IsParentProcess());
  UC_LOG_LEAK(
      ("UrlClassifierFeatureConsentManagerAnnotation::MaybeInitialize"));

  if (!gFeatureConsentManagerAnnotation) {
    gFeatureConsentManagerAnnotation =
        new UrlClassifierFeatureConsentManagerAnnotation();
    gFeatureConsentManagerAnnotation->InitializePreferences();
  }
}

/* static */
void UrlClassifierFeatureConsentManagerAnnotation::MaybeShutdown() {
  UC_LOG_LEAK(("UrlClassifierFeatureConsentManagerAnnotation::MaybeShutdown"));

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_uccma_has_singleton(gFeatureConsentManagerAnnotation ? 1u : 0u) !=
      0) {
#else
  if (gFeatureConsentManagerAnnotation) {
#endif
    gFeatureConsentManagerAnnotation->ShutdownPreferences();
    gFeatureConsentManagerAnnotation = nullptr;
  }
}

/* static */
already_AddRefed<UrlClassifierFeatureConsentManagerAnnotation>
UrlClassifierFeatureConsentManagerAnnotation::MaybeCreate(
    nsIChannel* aChannel) {
  MOZ_ASSERT(aChannel);

  UC_LOG_LEAK(
      ("UrlClassifierFeatureConsentManagerAnnotation::MaybeCreate - channel %p",
       aChannel));

  const bool prefOn = StaticPrefs::
      privacy_trackingprotection_consentmanager_annotate_channels();
  const bool tpOn =
      prefOn && ScopedPrefs::BoolPrefScoped(
                    ScopedPrefs::PRIVACY_TRACKINGPROTECTION_ENABLED, aChannel);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_uccma_skip_create(prefOn ? 1u : 0u, tpOn ? 1u : 0u) != 0) {
    return nullptr;
  }
#else
  if (!prefOn) {
    return nullptr;
  }
  // We also don't need to annotate the channel if we are not blocking trackers
  if (!tpOn) {
    return nullptr;
  }
#endif

  RefPtr<nsILoadInfo> loadInfo = aChannel->LoadInfo();
  bool isThirdParty = loadInfo->GetIsThirdPartyContextToTopWindow();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_uccma_skip_first_party(isThirdParty ? 1u : 0u) != 0) {
    return nullptr;
  }
#else
  if (!isThirdParty) {
    return nullptr;
  }
#endif

  MaybeInitialize();
  MOZ_ASSERT(gFeatureConsentManagerAnnotation);

  RefPtr<UrlClassifierFeatureConsentManagerAnnotation> self =
      gFeatureConsentManagerAnnotation;
  return self.forget();
}

/* static */
already_AddRefed<nsIUrlClassifierFeature>
UrlClassifierFeatureConsentManagerAnnotation::GetIfNameMatches(
    const nsACString& aName) {
  if (!aName.EqualsLiteral(CONSENTMANAGER_ANNOTATION_FEATURE_NAME)) {
    return nullptr;
  }

  MaybeInitialize();
  MOZ_ASSERT(gFeatureConsentManagerAnnotation);

  RefPtr<UrlClassifierFeatureConsentManagerAnnotation> self =
      gFeatureConsentManagerAnnotation;
  return self.forget();
}

NS_IMETHODIMP
UrlClassifierFeatureConsentManagerAnnotation::ProcessChannel(
    nsIChannel* aChannel, const nsTArray<nsCString>& aList,
    const nsTArray<nsCString>& aHashes, bool* aShouldContinue) {
  NS_ENSURE_ARG_POINTER(aChannel);
  NS_ENSURE_ARG_POINTER(aShouldContinue);

  // This is not a blocking feature.
  *aShouldContinue = true;

  UC_LOG(
      ("UrlClassifierFeatureConsentManagerAnnotation::ProcessChannel - "
       "annotating channel %p",
       aChannel));

  static std::vector<UrlClassifierCommon::ClassificationData>
      sClassificationData = {
          {"consent-manager-track-"_ns,
           nsIClassifiedChannel::ClassificationFlags::
               CLASSIFIED_CONSENTMANAGER},
      };

  uint32_t flags = UrlClassifierCommon::TablesToClassificationFlags(
      aList, sClassificationData,
      nsIClassifiedChannel::ClassificationFlags::CLASSIFIED_CONSENTMANAGER);

  UrlClassifierCommon::SetTrackingInfo(aChannel, aList, aHashes);

  ChannelClassifierUtils::AnnotateChannelWithoutNotifying(aChannel, flags);

  return NS_OK;
}

NS_IMETHODIMP
UrlClassifierFeatureConsentManagerAnnotation::GetURIByListType(
    nsIChannel* aChannel, nsIUrlClassifierFeature::listType aListType,
    nsIUrlClassifierFeature::URIType* aURIType, nsIURI** aURI) {
  NS_ENSURE_ARG_POINTER(aChannel);
  NS_ENSURE_ARG_POINTER(aURIType);
  NS_ENSURE_ARG_POINTER(aURI);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_uccma_is_blocklist(
          static_cast<uint32_t>(aListType),
          static_cast<uint32_t>(nsIUrlClassifierFeature::blocklist)) != 0) {
#else
  if (aListType == nsIUrlClassifierFeature::blocklist) {
#endif
    *aURIType = nsIUrlClassifierFeature::blocklistURI;
    return aChannel->GetURI(aURI);
  }

  MOZ_ASSERT(aListType == nsIUrlClassifierFeature::entitylist);

  *aURIType = nsIUrlClassifierFeature::pairwiseEntitylistURI;
  return UrlClassifierCommon::CreatePairwiseEntityListURI(aChannel, aURI);
}

}  // namespace net
}  // namespace mozilla

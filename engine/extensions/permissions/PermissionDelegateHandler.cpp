/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/PermissionDelegateHandler.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "nsPIDOMWindow.h"
#include "nsIPrincipal.h"
#include "nsContentPermissionHelper.h"

#include "mozilla/BasePrincipal.h"
#include "mozilla/StaticPrefs_permissions.h"
#include "mozilla/dom/BrowsingContext.h"
#include "mozilla/dom/Document.h"
#include "mozilla/dom/PermissionsPolicyUtils.h"
#include "mozilla/dom/WindowContext.h"
#include "mozilla/PermissionManager.h"

using namespace mozilla::dom;

namespace mozilla {

typedef PermissionDelegateHandler::PermissionDelegatePolicy DelegatePolicy;
typedef PermissionDelegateHandler::PermissionDelegateInfo DelegateInfo;

// Particular type of permissions to care about. We decide cases by case and
// give various types of controls over each of these.
static const DelegateInfo sPermissionsMap[] = {
    // Permissions API map. All permission names have to be in lowercase.
    {"geo", u"geolocation", DelegatePolicy::eDelegateUsePermissionsPolicy},
    // The same with geo, but we support both to save some conversions between
    // "geo" and "geolocation"
    {"geolocation", u"geolocation",
     DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"desktop-notification", nullptr,
     DelegatePolicy::ePersistDeniedCrossOrigin},
    {"persistent-storage", nullptr, DelegatePolicy::ePersistDeniedCrossOrigin},
    {"vibration", nullptr, DelegatePolicy::ePersistDeniedCrossOrigin},
    {"midi", nullptr, DelegatePolicy::eDelegateUseIframeOrigin},
    // Like "midi" but with sysex support.
    {"midi-sysex", nullptr, DelegatePolicy::eDelegateUseIframeOrigin},
    {"serial", nullptr, DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"storage-access", nullptr, DelegatePolicy::eDelegateUseIframeOrigin},
    {"camera", u"camera", DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"microphone", u"microphone",
     DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"screen", u"display-capture",
     DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"xr", u"xr-spatial-tracking",
     DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"loopback-network", u"loopback-network",
     DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"local-network", u"local-network",
     DelegatePolicy::eDelegateUsePermissionsPolicy},

    {"screen-wake-lock", u"screen-wake-lock",
     DelegatePolicy::eDelegateUsePermissionsPolicy},
    {"speech-recognition-model-download", nullptr,
     DelegatePolicy::eDelegateUseIframeOrigin},
    // Canvas extraction under fingerprinting protection. Third-party frames
    // also use the top-level permission, unless they are blocked separately
    // by RFPTarget::CanvasExtractionFromThirdPartiesIsBlocked.
    {"canvas", nullptr, DelegatePolicy::eDelegateUseTopOrigin}};

static_assert(PermissionDelegateHandler::DELEGATED_PERMISSION_COUNT ==
                  (sizeof(sPermissionsMap) / sizeof(DelegateInfo)),
              "The PermissionDelegateHandler::DELEGATED_PERMISSION_COUNT must "
              "match to the "
              "length of sPermissionsMap. Please update it.");

NS_IMPL_CYCLE_COLLECTION(PermissionDelegateHandler)
NS_IMPL_CYCLE_COLLECTING_ADDREF(PermissionDelegateHandler)
NS_IMPL_CYCLE_COLLECTING_RELEASE(PermissionDelegateHandler)

NS_INTERFACE_MAP_BEGIN_CYCLE_COLLECTION(PermissionDelegateHandler)
  NS_INTERFACE_MAP_ENTRY(nsIPermissionDelegateHandler)
  NS_INTERFACE_MAP_ENTRY(nsISupports)
NS_INTERFACE_MAP_END

PermissionDelegateHandler::PermissionDelegateHandler(dom::Document* aDocument)
    : mDocument(aDocument) {
  MOZ_ASSERT(aDocument);
}

/* static */
const DelegateInfo* PermissionDelegateHandler::GetPermissionDelegateInfo(
    const nsAString& aPermissionName) {
#ifdef MOZ_FIREBLOOD_GECKO
  const uint16_t* fb_u16 =
      reinterpret_cast<const uint16_t*>(aPermissionName.BeginReading());
  const uint64_t fb_u16_len = static_cast<uint64_t>(aPermissionName.Length());
  for (const auto& perm : sPermissionsMap) {
    if (fb_mod_u16_eq_ascii_ci(
            fb_u16, fb_u16_len,
            reinterpret_cast<const uint8_t*>(perm.mPermissionName),
            static_cast<uint64_t>(::strlen(perm.mPermissionName))) != 0) {
      return &perm;
    }
  }
#else
  nsAutoString lowerContent(aPermissionName);
  ToLowerCase(lowerContent);

  for (const auto& perm : sPermissionsMap) {
    if (lowerContent.EqualsASCII(perm.mPermissionName)) {
      return &perm;
    }
  }
#endif

  return nullptr;
}

NS_IMETHODIMP
PermissionDelegateHandler::MaybeUnsafePermissionDelegate(
    const nsTArray<nsCString>& aTypes, bool* aMaybeUnsafe) {
  *aMaybeUnsafe = false;
  for (auto& type : aTypes) {
    const DelegateInfo* info =
        GetPermissionDelegateInfo(NS_ConvertUTF8toUTF16(type));
    if (!info) {
      continue;
    }

    nsAutoString featureName(info->mFeatureName);
    if (PermissionsPolicyUtils::IsFeatureUnsafeAllowedAll(mDocument,
                                                          featureName)) {
      *aMaybeUnsafe = true;
      return NS_OK;
    }
  }

  return NS_OK;
}

/* static */
nsresult PermissionDelegateHandler::GetDelegatePrincipal(
    const nsACString& aType, nsIContentPermissionRequest* aRequest,
    nsIPrincipal** aResult) {
  MOZ_ASSERT(aRequest);

  const DelegateInfo* info =
      GetPermissionDelegateInfo(NS_ConvertUTF8toUTF16(aType));
  if (!info) {
    *aResult = nullptr;
    return NS_OK;
  }

  if (info->mPolicy == DelegatePolicy::eDelegateUseTopOrigin ||
      info->mPolicy == DelegatePolicy::eDelegateUsePermissionsPolicy) {
    return aRequest->GetTopLevelPrincipal(aResult);
  }

  return aRequest->GetPrincipal(aResult);
}

bool PermissionDelegateHandler::Initialize() {
  MOZ_ASSERT(mDocument);

  mPermissionManager = PermissionManager::GetInstance();
  if (!mPermissionManager) {
    return false;
  }

  mPrincipal = mDocument->NodePrincipal();
  return true;
}

static bool IsCrossOriginContentToTop(Document* aDocument) {
  MOZ_ASSERT(aDocument);

  RefPtr<BrowsingContext> bc = aDocument->GetBrowsingContext();
  if (!bc) {
    return true;
  }
  RefPtr<BrowsingContext> topBC = bc->Top();

  // In Fission, we can know if it is cross-origin by checking whether both
  // contexts in the same process. So, If they are not in the same process, we
  // can say that it's cross-origin.
  if (!topBC->IsInProcess()) {
    return true;
  }

  RefPtr<Document> topDoc = topBC->GetDocument();
  if (!topDoc) {
    return true;
  }

  nsCOMPtr<nsIPrincipal> topLevelPrincipal = topDoc->NodePrincipal();

  return !aDocument->NodePrincipal()->Subsumes(topLevelPrincipal);
}

// As under the default 'self' allowlist of Permissions Policy, which an opaque
// origin never matches, an opaque origin does not inherit a permission
// delegated to the top-level origin.
static bool IsOpaqueOriginDeniedTopDelegation(const DelegateInfo* aInfo,
                                              nsIPrincipal* aPrincipal) {
  return aInfo->mPolicy == DelegatePolicy::eDelegateUseTopOrigin &&
         aPrincipal->GetIsNullPrincipal();
}

bool PermissionDelegateHandler::HasPermissionsPolicyAllowed(
    const DelegateInfo* info) const {
  if (info->mPolicy != DelegatePolicy::eDelegateUsePermissionsPolicy ||
      !info->mFeatureName) {
    return true;
  }

  nsAutoString featureName(info->mFeatureName);
  return PermissionsPolicyUtils::IsFeatureAllowed(mDocument, featureName);
}

bool PermissionDelegateHandler::HasPermissionDelegated(
    const nsACString& aType) const {
  MOZ_ASSERT(mDocument);

  // System principal should have right to make permission request
  if (mPrincipal->IsSystemPrincipal()) {
    return true;
  }

  const DelegateInfo* info =
      GetPermissionDelegateInfo(NS_ConvertUTF8toUTF16(aType));
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pdh_no_info_or_denied_a(info ? (HasPermissionsPolicyAllowed(info) ? 2 : 1) : 0) != 0) {
  #else
  if (!info || !HasPermissionsPolicyAllowed(info)) {
  #endif
    return false;
  }

  if (info->mPolicy == DelegatePolicy::ePersistDeniedCrossOrigin &&
      !mDocument->IsTopLevelContentDocument() &&
      IsCrossOriginContentToTop(mDocument)) {
    return false;
  }

  if (IsOpaqueOriginDeniedTopDelegation(info, mPrincipal)) {
    return false;
  }

  return true;
}

nsresult PermissionDelegateHandler::GetPermission(const nsACString& aType,
                                                  uint32_t* aPermission,
                                                  bool aExactHostMatch) {
  MOZ_ASSERT(mDocument);
  MOZ_ASSERT(mPrincipal);

  if (mPrincipal->IsSystemPrincipal()) {
    *aPermission = nsIPermissionManager::ALLOW_ACTION;
    return NS_OK;
  }

  const DelegateInfo* info =
      GetPermissionDelegateInfo(NS_ConvertUTF8toUTF16(aType));
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pdh_no_info_or_denied_b(info ? (HasPermissionsPolicyAllowed(info) ? 2 : 1) : 0) != 0) {
  #else
  if (!info || !HasPermissionsPolicyAllowed(info)) {
  #endif
    *aPermission = nsIPermissionManager::DENY_ACTION;
    return NS_OK;
  }

  nsresult (NS_STDCALL nsIPermissionManager::*testPermission)(
      nsIPrincipal*, const nsACString&, uint32_t*) =
      aExactHostMatch ? &nsIPermissionManager::TestExactPermissionFromPrincipal
                      : &nsIPermissionManager::TestPermissionFromPrincipal;

  if (info->mPolicy == DelegatePolicy::ePersistDeniedCrossOrigin &&
      !mDocument->IsTopLevelContentDocument() &&
      IsCrossOriginContentToTop(mDocument)) {
    *aPermission = nsIPermissionManager::DENY_ACTION;
    return NS_OK;
  }

  if (IsOpaqueOriginDeniedTopDelegation(info, mPrincipal)) {
    *aPermission = nsIPermissionManager::DENY_ACTION;
    return NS_OK;
  }

  nsIPrincipal* principal = mPrincipal;
  // If we cannot get the browsing context from the document, we fallback to use
  // the prinicpal of the document to test the permission.
  RefPtr<BrowsingContext> bc = mDocument->GetBrowsingContext();

  if ((info->mPolicy == DelegatePolicy::eDelegateUseTopOrigin ||
       info->mPolicy == DelegatePolicy::eDelegateUsePermissionsPolicy) &&
      bc) {
    RefPtr<WindowContext> topWC = bc->GetTopWindowContext();

    if (topWC && topWC->IsInProcess()) {
      // If the top-level window context is in the same process, we directly get
      // the node principal from the top-level document to test the permission.
      // We cannot check the lists in the window context in this case since the
      // 'perm-changed' could be notified in the iframe before the top-level in
      // certain cases, for example, request permissions in first-party iframes.
      // In this case, the list in window context hasn't gotten updated, so it
      // would has an out-dated value until the top-level window get the
      // observer. So, we have to test permission manager directly if we can.
      RefPtr<Document> topDoc = topWC->GetBrowsingContext()->GetDocument();

      if (topDoc) {
        principal = topDoc->NodePrincipal();
      }
    } else if (topWC) {
      // Get the delegated permissions from the top-level window context.
      DelegatedPermissionList list =
          aExactHostMatch ? topWC->GetDelegatedExactHostMatchPermissions()
                          : topWC->GetDelegatedPermissions();
      size_t idx = std::distance(sPermissionsMap, info);
      *aPermission = list.mPermissions[idx];
      return NS_OK;
    }
  }

  nsresult rv =
      (mPermissionManager->*testPermission)(principal, aType, aPermission);
  NS_ENSURE_SUCCESS(rv, rv);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pdh2_unknown_with_bc(*aPermission, nsIPermissionManager::UNKNOWN_ACTION, bc ? 1 : 0) != 0) {
#else
  if (*aPermission == nsIPermissionManager::UNKNOWN_ACTION && bc) {
#endif
    uint64_t browserId = bc->Top()->BrowserId();
    if (browserId) {
      uint32_t browserPerm = nsIPermissionManager::UNKNOWN_ACTION;
      mPermissionManager->TestForBrowser(principal, aType, browserId,
                                         &browserPerm);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_pdh2_known_perm_1(browserPerm, nsIPermissionManager::UNKNOWN_ACTION) != 0) {
#else
      if (browserPerm != nsIPermissionManager::UNKNOWN_ACTION) {
#endif
        *aPermission = browserPerm;
      }
    }
  }

  return NS_OK;
}

nsresult PermissionDelegateHandler::GetPermissionForPermissionsAPI(
    const nsACString& aType, uint32_t* aPermission) {
  return GetPermission(aType, aPermission, false);
}

void PermissionDelegateHandler::PopulateAllDelegatedPermissions() {
  MOZ_ASSERT(mDocument);
  MOZ_ASSERT(mPermissionManager);

  // We only populate the delegated permissions for the top-level content.
  if (!mDocument->IsTopLevelContentDocument()) {
    return;
  }

  RefPtr<WindowContext> wc = mDocument->GetWindowContext();
  NS_ENSURE_TRUE_VOID(wc && !wc->IsDiscarded());

  DelegatedPermissionList list;
  DelegatedPermissionList exactHostMatchList;

  RefPtr<BrowsingContext> bc = mDocument->GetBrowsingContext();
  uint64_t browserId = bc ? bc->Top()->BrowserId() : 0;

  for (const auto& perm : sPermissionsMap) {
    size_t idx = std::distance(sPermissionsMap, &perm);

    nsDependentCString type(perm.mPermissionName);
    // Populate the permission.
    uint32_t permission = nsIPermissionManager::UNKNOWN_ACTION;
    (void)mPermissionManager->TestPermissionFromPrincipal(mPrincipal, type,
                                                          &permission);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_pdh2_unknown_with_bid_1(permission, nsIPermissionManager::UNKNOWN_ACTION, browserId) != 0) {
#else
    if (permission == nsIPermissionManager::UNKNOWN_ACTION && browserId) {
#endif
      uint32_t browserPerm = nsIPermissionManager::UNKNOWN_ACTION;
      mPermissionManager->TestForBrowser(mPrincipal, type, browserId,
                                         &browserPerm);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_pdh2_known_perm_2(browserPerm, nsIPermissionManager::UNKNOWN_ACTION) != 0) {
#else
      if (browserPerm != nsIPermissionManager::UNKNOWN_ACTION) {
#endif
        permission = browserPerm;
      }
    }
    list.mPermissions[idx] = permission;

    // Populate the exact-host-match permission.
    permission = nsIPermissionManager::UNKNOWN_ACTION;
    (void)mPermissionManager->TestExactPermissionFromPrincipal(mPrincipal, type,
                                                               &permission);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_pdh2_unknown_with_bid_2(permission, nsIPermissionManager::UNKNOWN_ACTION, browserId) != 0) {
#else
    if (permission == nsIPermissionManager::UNKNOWN_ACTION && browserId) {
#endif
      uint32_t browserPerm = nsIPermissionManager::UNKNOWN_ACTION;
      mPermissionManager->TestForBrowser(mPrincipal, type, browserId,
                                         &browserPerm);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_pdh2_known_perm_3(browserPerm, nsIPermissionManager::UNKNOWN_ACTION) != 0) {
#else
      if (browserPerm != nsIPermissionManager::UNKNOWN_ACTION) {
#endif
        permission = browserPerm;
      }
    }
    exactHostMatchList.mPermissions[idx] = permission;
  }

  WindowContext::Transaction txn;
  txn.SetDelegatedPermissions(list);
  txn.SetDelegatedExactHostMatchPermissions(exactHostMatchList);
  MOZ_ALWAYS_SUCCEEDS(txn.Commit(wc));
}

void PermissionDelegateHandler::UpdateDelegatedPermission(
    const nsACString& aType) {
  MOZ_ASSERT(mDocument);
  MOZ_ASSERT(mPermissionManager);

  // We only update the delegated permission for the top-level content.
  if (!mDocument->IsTopLevelContentDocument()) {
    return;
  }

  RefPtr<WindowContext> wc = mDocument->GetWindowContext();
  NS_ENSURE_TRUE_VOID(wc);

  const DelegateInfo* info =
      GetPermissionDelegateInfo(NS_ConvertUTF8toUTF16(aType));
  if (!info) {
    return;
  }
  size_t idx = std::distance(sPermissionsMap, info);

  WindowContext::Transaction txn;
  bool changed = false;
  DelegatedPermissionList list = wc->GetDelegatedPermissions();

  if (UpdateDelegatePermissionInternal(
          list, aType, idx,
          &nsIPermissionManager::TestPermissionFromPrincipal)) {
    txn.SetDelegatedPermissions(list);
    changed = true;
  }

  DelegatedPermissionList exactHostMatchList =
      wc->GetDelegatedExactHostMatchPermissions();

  if (UpdateDelegatePermissionInternal(
          exactHostMatchList, aType, idx,
          &nsIPermissionManager::TestExactPermissionFromPrincipal)) {
    txn.SetDelegatedExactHostMatchPermissions(exactHostMatchList);
    changed = true;
  }

  // We only commit if there is any change of permissions.
  if (changed) {
    MOZ_ALWAYS_SUCCEEDS(txn.Commit(wc));
  }
}

bool PermissionDelegateHandler::UpdateDelegatePermissionInternal(
    PermissionDelegateHandler::DelegatedPermissionList& aList,
    const nsACString& aType, size_t aIdx,
    nsresult (NS_STDCALL nsIPermissionManager::*aTestFunc)(nsIPrincipal*,
                                                           const nsACString&,
                                                           uint32_t*)) {
  MOZ_ASSERT(aTestFunc);
  MOZ_ASSERT(mPermissionManager);
  MOZ_ASSERT(mPrincipal);

  uint32_t permission = nsIPermissionManager::UNKNOWN_ACTION;
  (void)(mPermissionManager->*aTestFunc)(mPrincipal, aType, &permission);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pdh2_is_unknown(permission, nsIPermissionManager::UNKNOWN_ACTION) != 0) {
#else
  if (permission == nsIPermissionManager::UNKNOWN_ACTION) {
#endif
    RefPtr<BrowsingContext> bc = mDocument->GetBrowsingContext();
    if (bc) {
      uint64_t browserId = bc->Top()->BrowserId();
      if (browserId) {
        uint32_t browserPerm = nsIPermissionManager::UNKNOWN_ACTION;
        mPermissionManager->TestForBrowser(mPrincipal, aType, browserId,
                                           &browserPerm);
#ifdef MOZ_FIREBLOOD_GECKO
        if (fb_mod_pdh2_known_perm_4(browserPerm, nsIPermissionManager::UNKNOWN_ACTION) != 0) {
#else
        if (browserPerm != nsIPermissionManager::UNKNOWN_ACTION) {
#endif
          permission = browserPerm;
        }
      }
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_pdh2_perm_changed(aList.mPermissions[aIdx], permission) != 0) {
#else
  if (aList.mPermissions[aIdx] != permission) {
#endif
    aList.mPermissions[aIdx] = permission;
    return true;
  }

  return false;
}

}  // namespace mozilla

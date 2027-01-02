/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "VisitInfo.h"
#include "nsIURI.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace places {

////////////////////////////////////////////////////////////////////////////////
//// VisitInfo

VisitInfo::VisitInfo(int64_t aVisitId, PRTime aVisitDate,
                     uint32_t aTransitionType,
                     already_AddRefed<nsIURI> aReferrer)
    : mVisitId(aVisitId),
      mVisitDate(aVisitDate),
      mTransitionType(aTransitionType),
      mReferrer(aReferrer) {}

VisitInfo::~VisitInfo() = default;

////////////////////////////////////////////////////////////////////////////////
//// mozIVisitInfo

NS_IMETHODIMP
VisitInfo::GetVisitId(int64_t* _visitId) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_vi_id_ok(mVisitId) != 0);
#endif
  *_visitId = mVisitId;
  return NS_OK;
}

NS_IMETHODIMP
VisitInfo::GetVisitDate(PRTime* _visitDate) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_vi_date_valid(mVisitDate) != 0);
#endif
  *_visitDate = mVisitDate;
  return NS_OK;
}

NS_IMETHODIMP
VisitInfo::GetTransitionType(uint32_t* _transitionType) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_vi_trans_nonzero(mTransitionType) != 0);
#endif
  *_transitionType = mTransitionType;
  return NS_OK;
}

NS_IMETHODIMP
VisitInfo::GetReferrerURI(nsIURI** _referrer) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_vi_has_ref(mReferrer ? 1 : 0) != 0) {
    NS_ADDREF(*_referrer = mReferrer);
  } else {
    *_referrer = nullptr;
  }
#else
  NS_IF_ADDREF(*_referrer = mReferrer);
#endif
  return NS_OK;
}

////////////////////////////////////////////////////////////////////////////////
//// nsISupports

NS_IMPL_ISUPPORTS(VisitInfo, mozIVisitInfo)

}  // namespace places
}  // namespace mozilla

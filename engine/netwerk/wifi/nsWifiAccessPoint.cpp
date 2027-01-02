/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsWifiAccessPoint.h"

#include "mozilla/Logging.h"
#include "nsString.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

extern mozilla::LazyLogModule gWifiMonitorLog;
#define LOG(args) MOZ_LOG(gWifiMonitorLog, mozilla::LogLevel::Debug, args)

NS_IMPL_ISUPPORTS(nsWifiAccessPoint, nsIWifiAccessPoint)

nsWifiAccessPoint::nsWifiAccessPoint() {
  // make sure these are null terminated (because we are paranoid)
  mMac[0] = '\0';
  mSsid[0] = '\0';
  mSsidLen = 0;
  mSignal = -1000;
}

NS_IMETHODIMP nsWifiAccessPoint::GetMac(nsACString& aMac) {
  aMac.Assign(mMac);
  return NS_OK;
}

NS_IMETHODIMP nsWifiAccessPoint::GetSsid(nsAString& aSsid) {
  // just assign and embedded nulls will truncate resulting
  // in a displayable string.
  aSsid.AssignASCII(mSsid);
  return NS_OK;
}

NS_IMETHODIMP nsWifiAccessPoint::GetRawSSID(nsACString& aRawSsid) {
  aRawSsid.Assign(mSsid, mSsidLen);  // SSIDs are 32 chars long
  return NS_OK;
}

NS_IMETHODIMP nsWifiAccessPoint::GetSignal(int32_t* aSignal) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_net_wap_has_out(aSignal ? 1u : 0u) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG(aSignal);
#endif
  *aSignal = mSignal;
  return NS_OK;
}

int nsWifiAccessPoint::Compare(const nsWifiAccessPoint& o) const {
  int ret = strcmp(mMac, o.mMac);
  if (ret) {
    return ret;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  ret = fb_net_wap_cmp_u32(static_cast<uint32_t>(mSsidLen),
                           static_cast<uint32_t>(o.mSsidLen));
  if (ret != 0) {
    return ret;
  }
  ret = strncmp(mSsid, o.mSsid, mSsidLen);
  if (ret) {
    return ret;
  }
  return fb_net_wap_cmp_i32(mSignal, o.mSignal);
#else
  if (mSsidLen != o.mSsidLen) {
    return (mSsidLen < o.mSsidLen) ? -1 : 1;
  }
  ret = strncmp(mSsid, o.mSsid, mSsidLen);
  if (ret) {
    return ret;
  }
  if (mSignal == o.mSignal) {
    return 0;
  }
  return (mSignal < o.mSignal) ? -1 : 1;
#endif
}

bool nsWifiAccessPoint::operator==(const nsWifiAccessPoint& o) const {
  LOG(("nsWifiAccessPoint comparing %s->%s | %s->%s | %d -> %d\n", mSsid,
       o.mSsid, mMac, o.mMac, mSignal, o.mSignal));
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_net_wap_is_equal(Compare(o)) != 0;
#else
  return Compare(o) == 0;
#endif
}

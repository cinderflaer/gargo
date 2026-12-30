/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsUUIDGenerator.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsUUIDGenerator, nsIUUIDGenerator)

NS_IMETHODIMP
nsUUIDGenerator::GenerateUUID(nsID** aRet) {
  nsID* id = static_cast<nsID*>(moz_xmalloc(sizeof(nsID)));

  nsresult rv = GenerateUUIDInPlace(id);
  if (NS_FAILED(rv)) {
    free(id);
    return rv;
  }

  *aRet = id;
  return rv;
}

NS_IMETHODIMP
nsUUIDGenerator::GenerateUUIDInPlace(nsID* aId) {
  nsresult rv = nsID::GenerateUUIDInPlace(*aId);
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_SUCCEEDED(rv) && aId) {
    uint8_t fbUuidBuf[40];
    uint64_t fbUuidLen = 0;
    (void)fb_uuid_v4_from_bytes(reinterpret_cast<const uint8_t*>(aId),
                                sizeof(nsID), fbUuidBuf, sizeof(fbUuidBuf),
                                &fbUuidLen);
  }
#endif
  return rv;
}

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
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_uug_gen_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    free(id);
    return rv;
  }

  *aRet = id;
  return rv;
}

NS_IMETHODIMP
nsUUIDGenerator::GenerateUUIDInPlace(nsID* aId) {
  nsresult rv = nsID::GenerateUUIDInPlace(*aId);
  return rv;
}

/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsRandomGenerator.h"

#include "ScopedNSSTypes.h"
#include "mozilla/UniquePtrExtensions.h"
#include "nsNSSComponent.h"
#include "pk11pub.h"
#include "prerror.h"
#include "secerr.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

NS_IMPL_ISUPPORTS(nsRandomGenerator, nsIRandomGenerator)

NS_IMETHODIMP
nsRandomGenerator::GenerateRandomBytes(uint32_t aLength, uint8_t** aBuffer) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_rng_buf_ok(aBuffer ? 1u : 0u)) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG_POINTER(aBuffer);
#endif
  *aBuffer = nullptr;

  mozilla::UniqueFreePtr<uint8_t> buf(
      static_cast<uint8_t*>(moz_xmalloc(aLength)));
  nsresult rv = GenerateRandomBytesInto(buf.get(), aLength);
  NS_ENSURE_SUCCESS(rv, rv);

  *aBuffer = buf.release();
  return NS_OK;
}

NS_IMETHODIMP
nsRandomGenerator::GenerateRandomBytesInto(uint8_t* aBuffer, uint32_t aLength) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_rng_buf_ok(aBuffer ? 1u : 0u)) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG_POINTER(aBuffer);
#endif

  mozilla::UniquePK11SlotInfo slot(PK11_GetInternalSlot());
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_sec_rng_slot_ok(slot ? 1u : 0u)) {
    return NS_ERROR_FAILURE;
  }
#else
  if (!slot) {
    return NS_ERROR_FAILURE;
  }
#endif

  SECStatus srv = PK11_GenerateRandomOnSlot(slot.get(), aBuffer, aLength);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_sec_rng_sec_ok(srv == SECSuccess ? 1u : 0u) ? NS_OK
                                                        : NS_ERROR_FAILURE;
#else
  return srv == SECSuccess ? NS_OK : NS_ERROR_FAILURE;
#endif
}

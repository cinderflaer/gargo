/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5AtomTable.h"

#include "mozilla/HashFunctions.h"
#include "mozilla/MathAlgorithms.h"
#include "nsHashKeys.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

nsHtml5AtomTable::nsHtml5AtomTable() {
  static_assert((kRecentlyUsedSize & (kRecentlyUsedSize - 1)) == 0,
                "must be a power of two");
#ifdef DEBUG
  mPermittedLookupEventTarget = mozilla::GetCurrentSerialEventTarget();
#endif
}

nsHtml5AtomTable::~nsHtml5AtomTable() = default;

nsAtom* nsHtml5AtomTable::GetAtom(const nsAString& aKey) {
  MOZ_ASSERT(mPermittedLookupEventTarget->IsOnCurrentThread());
  // We index using the high bits of the scrambled hash rather than `hash %
  // size`. This stays well-distributed for the short, similar attribute values
  // we cache, so frequently-parsed strings don't evict each other.
  constexpr uint32_t kTableShift =
      mozilla::kHashNumberBits - mozilla::CeilingLog2(kRecentlyUsedSize);
  const uint32_t hash = mozilla::HashString(aKey);
#ifdef MOZ_FIREBLOOD_GECKO
  const uint32_t index =
      fb_xpcom_at5_table_index(mozilla::ScrambleHashCode(hash), kTableShift);
  nsAtom* atom = mRecentlyUsedParserAtoms[index];
  if (fb_xpcom_at5_has_cached(atom ? 1u : 0u) != 0u &&
      fb_xpcom_at5_is_pow2(kRecentlyUsedSize) != 0u) {
    const uint8_t hashEq = fb_xpcom_at5_hash_match(atom->hash(), hash);
    if (fb_xpcom_at5_key_match(hashEq, (hashEq != 0u && atom->Equals(aKey)) ? 1u : 0u) != 0u) {
      return atom;
    }
  }
#else
  const uint32_t index = mozilla::ScrambleHashCode(hash) >> kTableShift;
  if (nsAtom* atom = mRecentlyUsedParserAtoms[index]) {
    if (atom->hash() == hash && atom->Equals(aKey)) {
      return atom;
    }
  }
#endif

  RefPtr<nsAtom> atom = NS_Atomize(aKey, hash);
  nsAtom* ret = atom.get();
  mRecentlyUsedParserAtoms[index] = std::move(atom);
  return ret;
}

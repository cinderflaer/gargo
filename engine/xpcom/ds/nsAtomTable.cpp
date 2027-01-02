/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsAtomTable.h"

#include <type_traits>

#include "PLDHashTable.h"
#include "mozilla/AppShutdown.h"
#include "mozilla/Assertions.h"
#include "mozilla/Attributes.h"
#include "mozilla/HashFunctions.h"
#include "mozilla/MemoryReporting.h"
#include "mozilla/MruCache.h"
#include "mozilla/PodOperations.h"
#include "mozilla/RWLock.h"
#include "mozilla/TextUtils.h"
#include "nsAtom.h"
#include "nsCRTGlue.h"
#include "nsGkAtoms.h"
#include "nsHashKeys.h"
#include "nsPrintfCString.h"
#include "nsString.h"
#include "nsTHashtable.h"
#include "nsThreadUtils.h"
#include "nsUnicharUtils.h"
#include "prenv.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

// There are two kinds of atoms handled by this module.
//
// - Dynamic: the atom itself is heap allocated, as is the char buffer it
//   points to. |gAtomTable| holds weak references to dynamic atoms. When the
//   refcount of a dynamic atom drops to zero, we increment a static counter.
//   When that counter reaches a certain threshold, we iterate over the atom
//   table, removing and deleting dynamic atoms with refcount zero. This allows
//   us to avoid acquiring the atom table lock during normal refcounting.
//
// - Static: both the atom and its chars are statically allocated and
//   immutable, so it ignores all AddRef/Release calls.
//
// Note that gAtomTable is used on multiple threads, and has internal
// synchronization.

using namespace mozilla;

//----------------------------------------------------------------------

enum class GCKind {
  RegularOperation,
  Shutdown,
};

//----------------------------------------------------------------------

// gUnusedAtomCount is incremented when an atom loses its last reference
// (and thus turned into unused state), and decremented when an unused
// atom gets a reference again. The atom table relies on this value to
// schedule GC. This value can temporarily go below zero when multiple
// threads are operating the same atom, so it has to be signed so that
// we wouldn't use overflow value for comparison.
// See nsAtom::AddRef() and nsAtom::Release().
// This atomic can be accessed during the GC and other places where recorded
// events are not allowed, so its value is not preserved when recording or
// replaying.
Atomic<int32_t, ReleaseAcquire> nsDynamicAtom::gUnusedAtomCount;

nsDynamicAtom::nsDynamicAtom(already_AddRefed<mozilla::StringBuffer> aBuffer,
                             uint32_t aLength, uint32_t aHash,
                             bool aIsAsciiLowercase)
    : nsAtom(aLength, /* aIsStatic = */ false, aHash, aIsAsciiLowercase),
#ifdef MOZ_FIREBLOOD_GECKO
      mRefCnt(fb_xpcom_atom2_init_refcnt()),
#else
      mRefCnt(1),
#endif
      mStringBuffer(aBuffer) {}

nsDynamicAtom* nsDynamicAtom::Create(const nsAString& aString, uint32_t aHash) {
  // We tack the chars onto the end of the nsDynamicAtom object.
#ifdef MOZ_FIREBLOOD_GECKO
  bool isAsciiLower = true;
  {
    const char16_t* data = aString.Data();
    const uint32_t len = aString.Length();
    for (uint32_t i = 0; i < len; ++i) {
      if (fb_xpcom_atom2_is_ascii_code(data[i]) != 0u &&
          fb_xpcom_atom_is_ascii_lower_byte(static_cast<uint8_t>(data[i])) == 0u) {
        isAsciiLower = false;
        break;
      }
    }
  }
#else
  const bool isAsciiLower =
      ComputeIsAsciiLowercase(aString.Data(), aString.Length());
#endif
  RefPtr<mozilla::StringBuffer> buffer = aString.GetStringBuffer();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_atom2_has_buffer(buffer ? 1u : 0u) == 0u) {
#else
  if (!buffer) {
#endif
    buffer = mozilla::StringBuffer::Create(aString.Data(), aString.Length());
    if (MOZ_UNLIKELY(!buffer)) {
      MOZ_CRASH("Out of memory atomizing");
    }
  } else {
    MOZ_ASSERT(aString.IsTerminated(),
               "String buffers are always null-terminated");
  }
  auto* atom =
      new nsDynamicAtom(buffer.forget(), aString.Length(), aHash, isAsciiLower);
  MOZ_ASSERT(atom->String()[atom->GetLength()] == char16_t(0));
  MOZ_ASSERT(atom->Equals(aString));
  MOZ_ASSERT(atom->mHash == HashString(atom->String(), atom->GetLength()));
  MOZ_ASSERT(atom->mIsAsciiLowercase == isAsciiLower);
  return atom;
}

void nsDynamicAtom::Destroy(nsDynamicAtom* aAtom) { delete aAtom; }

void nsAtom::ToString(nsAString& aString) const {
  // See the comment on |mString|'s declaration.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_atom2_is_static(IsStatic() ? 1u : 0u) != 0u) {
#else
  if (IsStatic()) {
#endif
    // AssignLiteral() lets us assign without copying. This isn't a string
    // literal, but it's a static atom and thus has an unbounded lifetime,
    // which is what's important.
    aString.AssignLiteral(AsStatic()->String(), mLength);
  } else {
    aString.Assign(AsDynamic()->StringBuffer(), mLength);
  }
}

void nsAtom::ToUTF8String(nsACString& aBuf) const {
  CopyUTF16toUTF8(nsDependentString(GetUTF16String(), mLength), aBuf);
}

void nsAtom::AddSizeOfIncludingThis(MallocSizeOf aMallocSizeOf,
                                    AtomsSizes& aSizes) const {
  // Static atoms are in static memory, and so are not measured here.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_atom2_is_dynamic(IsDynamic() ? 1u : 0u) != 0u) {
    aSizes.mDynamicAtoms = static_cast<size_t>(
        fb_xpcom_atom2_add_dyn_size(aSizes.mDynamicAtoms, aMallocSizeOf(this)));
  }
#else
  if (IsDynamic()) {
    aSizes.mDynamicAtoms += aMallocSizeOf(this);
  }
#endif
}

//----------------------------------------------------------------------

struct AtomTableKey {
  explicit AtomTableKey(const nsStaticAtom* aAtom)
      : mUTF16String(aAtom->String()),
        mUTF8String(nullptr),
        mLength(aAtom->GetLength()),
        mHash(aAtom->hash()) {
    MOZ_ASSERT(HashString(mUTF16String, mLength) == mHash);
  }

  AtomTableKey(const char16_t* aUTF16String, uint32_t aLength, uint32_t aHash)
      : mUTF16String(aUTF16String),
        mUTF8String(nullptr),
        mLength(aLength),
        mHash(aHash) {
    MOZ_ASSERT(HashString(mUTF16String, mLength) == mHash);
  }

  AtomTableKey(const char16_t* aUTF16String, uint32_t aLength)
      : AtomTableKey(aUTF16String, aLength, HashString(aUTF16String, aLength)) {
  }

  AtomTableKey(const char* aUTF8String, uint32_t aLength)
      : mUTF16String(nullptr),
        mUTF8String(aUTF8String),
        mLength(aLength),
        mHash(HashUTF8AsUTF16(aUTF8String, aLength)) {}

  bool Equals(const nsAtom* aAtom) const {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_atom2_has_utf8(mUTF8String ? 1u : 0u) != 0u) {
      // UTF-8 can't encode lone surrogates, so atoms with them never match.
      bool hadUTF16Error = false;
      int32_t comparison = CompareUTF8toUTF16(
          nsDependentCSubstring(mUTF8String, mUTF8String + mLength),
          nsDependentAtomString(aAtom), &hadUTF16Error);
      return fb_xpcom_atom2_cmp_ok_no_err(comparison,
                                          hadUTF16Error ? 1u : 0u) != 0u;
    }
#else
    if (mUTF8String) {
      // UTF-8 can't encode lone surrogates, so atoms with them never match.
      bool hadUTF16Error = false;
      int32_t comparison = CompareUTF8toUTF16(
          nsDependentCSubstring(mUTF8String, mUTF8String + mLength),
          nsDependentAtomString(aAtom), &hadUTF16Error);
      return comparison == 0 && !hadUTF16Error;
    }
#endif
    return aAtom->Equals(mUTF16String, mLength);
  }

  const char16_t* mUTF16String;
  const char* mUTF8String;
  uint32_t mLength;
  uint32_t mHash;
};

struct AtomTableEntry : public PLDHashEntryHdr {
  using KeyType = const AtomTableKey&;
  using KeyTypePointer = const AtomTableKey*;

  explicit AtomTableEntry(KeyTypePointer aKey) : mAtom(nullptr) {
    // NOTE: We'll insert the entry with a null mAtom.
    // It is only initialized by the caller.
  }
  AtomTableEntry(AtomTableEntry&&) = default;

  // NOTE: GetKey cannot be implemented.
  bool KeyEquals(KeyTypePointer aKey) const { return aKey->Equals(mAtom); }

  static KeyTypePointer KeyToPointer(KeyType aKey) { return &aKey; }
  static PLDHashNumber HashKey(KeyTypePointer aKey) { return aKey->mHash; }

  enum { ALLOW_MEMMOVE = true };

  // These references are either to dynamic atoms, in which case they are
  // non-owning, or they are to static atoms, which aren't really refcounted.
  // See the comment at the top of this file for more details.
  nsAtom* MOZ_NON_OWNING_REF mAtom;
};

struct AtomCache : public MruCache<AtomTableKey, nsAtom*, AtomCache> {
  static HashNumber Hash(const AtomTableKey& aKey) { return aKey.mHash; }
  static bool Match(const AtomTableKey& aKey, const nsAtom* aVal) {
#ifdef MOZ_FIREBLOOD_GECKO
    const uint8_t heq = fb_xpcom_atom2_hash_eq(aVal->hash(), aKey.mHash);
    return fb_xpcom_atom2_cache_match(heq, aKey.Equals(aVal) ? 1u : 0u) != 0u;
#else
    return aVal->hash() == aKey.mHash && aKey.Equals(aVal);
#endif
  }
};

static AtomCache sRecentlyUsedMainThreadAtoms;

// Set-associative cache for short Latin-1 strings.
// Up to 7 chars + length are packed into a uint64_t unique signature used for
// indexing and equality checks.
// Signatures map to one of |kSets|, each holding |kWays| many atoms. Compared
// to a direct mapped cache, we can store multiple atoms for the same index and
// get a higher hit rate.
struct ShortAtomCache {
  static constexpr size_t kMaxLength = 7;
  static constexpr size_t kLogSize = 11;
  static constexpr size_t kLogWays = 2;

  static_assert(kLogWays <= kLogSize);

  static constexpr size_t kWays = size_t(1) << kLogWays;
  static constexpr size_t kLogSets = kLogSize - kLogWays;
  static constexpr size_t kSets = size_t(1) << kLogSets;

  using Signature = uint64_t;
  static constexpr Signature kInvalidSignature = 0;

  // A bucket of |kWays| many atoms that have the same index.
  struct Set {
    Signature mSigs[kWays];
    nsAtom* MOZ_NON_OWNING_REF mAtoms[kWays];
  };
  alignas(64) Set mSets[kSets] = {};

#ifdef HAVE_64BIT_BUILD
  // Together with the alignment, ensure all sets are aligned to cache lines
  static_assert(64 % sizeof(Set) == 0 || sizeof(Set) % 64 == 0);
#endif

  // Rotates to indicate which way to replace next if all are full in some set.
  uint8_t mNextWay = 0;

  // The UTF-8 and UTF-16 overloads must produce the same signature for the
  // same string, so the UTF-8 one only accepts ASCII: any byte > 0x7f starts
  // a multi-byte sequence that would need decoding first.
  template <typename CharT>
  static Signature TryMakeSignature(const CharT* aStr, size_t aLength) {
#ifdef MOZ_FIREBLOOD_GECKO
    if constexpr (sizeof(CharT) == 1) {
      return fb_xpcom_atom_short_sig_u8(reinterpret_cast<const uint8_t*>(aStr),
                                        static_cast<uint64_t>(aLength));
    } else {
      return fb_xpcom_atom_short_sig_u16(
          reinterpret_cast<const uint16_t*>(aStr),
          static_cast<uint64_t>(aLength));
    }
#else
    static_assert(sizeof(Signature) >= kMaxLength + 1);
    constexpr uint32_t kMaxChar = sizeof(CharT) == 1 ? 0x7f : 0xff;
    if (aLength == 0 || aLength > kMaxLength) {
      return kInvalidSignature;
    }
    Signature signature = aLength;
    for (size_t i = 0; i < aLength; i++) {
      const auto c = static_cast<std::make_unsigned_t<CharT>>(aStr[i]);
      if (c > kMaxChar) {
        return kInvalidSignature;
      }
      signature = (signature << 8) | static_cast<uint8_t>(c);
    }
    return signature;
#endif
  }

  // Index of the Set this signature falls into
  static size_t Index(Signature aSig) {
#ifdef MOZ_FIREBLOOD_GECKO
    return static_cast<size_t>(fb_xpcom_atom_short_index(aSig, kLogSets));
#else
    static constexpr uint64_t kGoldenRatio64 = 0x9e3779b97f4a7c15ull;
    return static_cast<size_t>((aSig * kGoldenRatio64) >> (64 - kLogSets));
#endif
  }

  nsAtom* Lookup(Signature aSig) const {
    const Set& set = mSets[Index(aSig)];
    for (size_t i = 0; i < kWays; i++) {
      if (set.mSigs[i] == aSig) {
        return set.mAtoms[i];
      }
    }
    return nullptr;
  }

  void Put(Signature aSig, nsAtom* aAtom) {
#ifdef MOZ_FIREBLOOD_GECKO
    MOZ_ASSERT(fb_xpcom_atom_is_valid_sig(aSig) != 0u);
#else
    MOZ_ASSERT(aSig != kInvalidSignature);
#endif

    Set& set = mSets[Index(aSig)];

    // prefer empty way, otherwise rotate which gets evicted
    size_t way = 0;
    while (way < kWays && set.mSigs[way] != kInvalidSignature) {
      ++way;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_atom_way_full(static_cast<uint64_t>(way), kWays) != 0u) {
#else
    if (way == kWays) {
#endif
      way = mNextWay;
#ifdef MOZ_FIREBLOOD_GECKO
      mNextWay = fb_xpcom_atom_next_way(mNextWay, kWays);
#else
      mNextWay = (mNextWay + 1) & (kWays - 1);
#endif
    }

    set.mSigs[way] = aSig;
    set.mAtoms[way] = aAtom;
  }

  void Clear() {
    PodArrayZero(mSets);
    mNextWay = 0;
  }
};

size_t TestGetShortAtomCacheSize() {
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<size_t>(fb_xpcom_atom_cache_size(ShortAtomCache::kLogSize));
#else
  return size_t(1) << ShortAtomCache::kLogSize;
#endif
}

static ShortAtomCache sShortAtomCache;

// In order to reduce locking contention for concurrent atomization, we segment
// the atom table into N subtables, each with a separate lock. If the hash
// values we use to select the subtable are evenly distributed, this reduces the
// probability of contention by a factor of N. See bug 1440824.
//
// NB: This is somewhat similar to the technique used by Java's
// ConcurrentHashTable.
class nsAtomSubTable {
  friend class nsAtomTable;
  mozilla::RWLock mLock;
  nsTHashtable<AtomTableEntry> mTable;
  nsAtomSubTable();
  void GCLocked(GCKind aKind) MOZ_REQUIRES(mLock);
  void AddSizeOfExcludingThisLocked(MallocSizeOf aMallocSizeOf,
                                    AtomsSizes& aSizes)
      MOZ_REQUIRES_SHARED(mLock);

  AtomTableEntry* Search(AtomTableKey& aKey) const MOZ_REQUIRES_SHARED(mLock) {
    // XXX There's no LockedForReadingByCurrentThread();
    return mTable.GetEntry(aKey);
  }

  AtomTableEntry* Add(AtomTableKey& aKey) MOZ_REQUIRES(mLock) {
    MOZ_ASSERT(mLock.LockedForWritingByCurrentThread());
    return static_cast<AtomTableEntry*>(mTable.PutEntry(aKey));  // Infallible
  }
};

// The outer atom table, which coordinates access to the inner array of
// subtables.
class nsAtomTable {
 public:
  nsAtomSubTable& SelectSubTable(AtomTableKey& aKey);
  void AddSizeOfIncludingThis(MallocSizeOf aMallocSizeOf, AtomsSizes& aSizes);
  void GC(GCKind aKind);
  already_AddRefed<nsAtom> Atomize(const nsAString& aUTF16String,
                                   uint32_t aHash);
  already_AddRefed<nsAtom> Atomize(const nsACString& aUTF8String);
  already_AddRefed<nsAtom> AtomizeMainThread(const nsAString& aUTF16String);
  already_AddRefed<nsAtom> AtomizeMainThread(const nsACString& aUTF8String);
  already_AddRefed<nsAtom> GetOrInsert(const nsAString& aUTF16String,
                                       AtomTableKey& key);
  already_AddRefed<nsAtom> GetOrInsert(const nsACString& aUTF8String,
                                       AtomTableKey& key);
  nsStaticAtom* GetStaticAtom(const nsAString& aUTF16String);
  void RegisterStaticAtoms(const nsStaticAtom* aAtoms, size_t aAtomsLen);

  // The result of this function may be imprecise if other threads are operating
  // on atoms concurrently. It's also slow, since it triggers a GC before
  // counting.
  size_t RacySlowCount();

  // We achieve measurable reduction in locking contention in parallel CSS
  // parsing by increasing the number of subtables up to 128. This has been
  // measured to have neglible impact on the performance of initialization, GC,
  // and shutdown.
  //
  // Another important consideration is memory, since we're adding fixed
  // overhead per content process, which we try to avoid. Measuring a
  // mostly-empty page [1] with various numbers of subtables, we get the
  // following deep sizes for the atom table:
  //       1 subtable:  278K
  //       8 subtables: 279K
  //      16 subtables: 282K
  //      64 subtables: 286K
  //     128 subtables: 290K
  //
  // So 128 subtables costs us 12K relative to a single table, and 4K relative
  // to 64 subtables. Conversely, measuring parallel (6 thread) CSS parsing on
  // tp6-facebook, a single table provides ~150ms of locking overhead per
  // thread, 64 subtables provides ~2-3ms of overhead, and 128 subtables
  // provides <1ms. And so while either 64 or 128 subtables would probably be
  // acceptable, achieving a measurable reduction in contention for 4k of fixed
  // memory overhead is probably worth it.
  //
  // [1] The numbers will look different for content processes with complex
  // pages loaded, but in those cases the actual atoms will dominate memory
  // usage and the overhead of extra tables will be negligible. We're mostly
  // interested in the fixed cost for nearly-empty content processes.
  constexpr static size_t kNumSubTables = 512;  // Must be power of two.

  // The atom table very quickly gets 10,000+ entries in it (or even 100,000+).
  // But choosing the best initial subtable length has some subtleties: we add
  // ~2700 static atoms at start-up, and then we start adding and removing
  // dynamic atoms. If we make the tables too big to start with, when the first
  // dynamic atom gets removed from a given table the load factor will be < 25%
  // and we will shrink it.
  //
  // So we first make the simplifying assumption that the atoms are more or less
  // evenly-distributed across the subtables (which is the case empirically).
  // Then, we take the total atom count when the first dynamic atom is removed
  // (~2700), divide that across the N subtables, and the largest capacity that
  // will allow each subtable to be > 25% full with that count.
  //
  // So want an initial subtable capacity less than (2700 / N) * 4 = 10800 / N.
  // Rounding down to the nearest power of two gives us 8192 / N. Since the
  // capacity is double the initial length, we end up with (4096 / N) per
  // subtable.
  constexpr static size_t kInitialSubTableSize = 4096 / kNumSubTables;

 private:
  nsAtomSubTable mSubTables[kNumSubTables];
};

// Static singleton instance for the atom table.
static nsAtomTable* gAtomTable;

nsAtomSubTable& nsAtomTable::SelectSubTable(AtomTableKey& aKey) {
  // There are a few considerations around how we select subtables.
  //
  // First, we want entries to be evenly distributed across the subtables.
  //
  // Second, we want to use hash bits that are as independent as possible from
  // the bits that determine an entry's position within a subtable. Each
  // subtable is a PLDHashTable, which scrambles the hash with
  // ScrambleHashCode() (a multiply by kGoldenRatioU32) and then uses the
  // resulting high bits. If we used correlated bits to select the subtable,
  // every entry within a given subtable would tend to land in the same slot,
  // leading to pessimal performance.
  //
  // The low bits of mHash used to satisfy both requirements, but HashString()
  // has weak avalanche in its low bits, so they aren't evenly distributed. So
  // we instead run a multiplicative hash with a different constant from
  // ScrambleHashCode() and use its high bits: those are well-distributed and
  // uncorrelated with the within-subtable position.
  static_assert((kNumSubTables & (kNumSubTables - 1)) == 0,
                "must be power of two");
  constexpr uint32_t kSubTableShift =
      mozilla::kHashNumberBits - mozilla::CeilingLog2(kNumSubTables);
  // A well-distributed odd multiplier, distinct from kGoldenRatioU32.
  constexpr uint32_t kSubTableMultiplier = 0xcc9e2d51;
  return mSubTables[mozilla::WrappingMultiply(aKey.mHash,
                                              kSubTableMultiplier) >>
                    kSubTableShift];
}

void nsAtomTable::AddSizeOfIncludingThis(MallocSizeOf aMallocSizeOf,
                                         AtomsSizes& aSizes) {
  MOZ_ASSERT(NS_IsMainThread());
  aSizes.mTable += aMallocSizeOf(this);
  for (auto& table : mSubTables) {
    AutoReadLock lock(table.mLock);
    table.AddSizeOfExcludingThisLocked(aMallocSizeOf, aSizes);
  }
}

void nsAtomTable::GC(GCKind aKind) {
  MOZ_ASSERT(NS_IsMainThread());
  sShortAtomCache.Clear();
  sRecentlyUsedMainThreadAtoms.Clear();

  // Note that this is effectively an incremental GC, since only one subtable
  // is locked at a time.
  for (auto& table : mSubTables) {
    AutoWriteLock lock(table.mLock);
    table.GCLocked(aKind);
  }

  // We would like to assert that gUnusedAtomCount matches the number of atoms
  // we found in the table which we removed. However, there are two problems
  // with this:
  // * We have multiple subtables, each with their own lock. For optimal
  //   performance we only want to hold one lock at a time, but this means
  //   that atoms can be added and removed between GC slices.
  // * Even if we held all the locks and performed all GC slices atomically,
  //   the locks are not acquired for AddRef() and Release() calls. This means
  //   we might see a gUnusedAtomCount value in between, say, AddRef()
  //   incrementing mRefCnt and it decrementing gUnusedAtomCount.
  //
  // So, we don't bother asserting that there are no unused atoms at the end of
  // a regular GC. But we can (and do) assert this just after the last GC at
  // shutdown.
  //
  // Note that, barring refcounting bugs, an atom can only go from a zero
  // refcount to a non-zero refcount while the atom table lock is held, so
  // so we won't try to resurrect a zero refcount atom while trying to delete
  // it.

  MOZ_ASSERT_IF(aKind == GCKind::Shutdown,
                nsDynamicAtom::gUnusedAtomCount == 0);
}

size_t nsAtomTable::RacySlowCount() {
  // Trigger a GC so that the result is deterministic modulo other threads.
  GC(GCKind::RegularOperation);
  size_t count = 0;
  for (auto& table : mSubTables) {
    AutoReadLock lock(table.mLock);
    count += table.mTable.Count();
  }

  return count;
}

nsAtomSubTable::nsAtomSubTable()
    : mLock("Atom Sub-Table Lock"), mTable(nsAtomTable::kInitialSubTableSize) {}

void nsAtomSubTable::GCLocked(GCKind aKind) {
  MOZ_ASSERT(NS_IsMainThread());
  MOZ_ASSERT(mLock.LockedForWritingByCurrentThread());

  int32_t removedCount = 0;  // A non-atomic temporary for cheaper increments.
  nsAutoCString nonZeroRefcountAtoms;
  uint32_t nonZeroRefcountAtomsCount = 0;
  for (auto i = mTable.Iter(); !i.Done(); i.Next()) {
    auto* entry = i.Get();
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_at2_is_static(entry->mAtom->IsStatic() ? 1 : 0) != 0) {
#else
    if (entry->mAtom->IsStatic()) {
#endif
      continue;
    }

    nsAtom* atom = entry->mAtom;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_at2_is_unused_dyn(
            atom->IsDynamic() ? 1 : 0,
            atom->IsDynamic() ? static_cast<uint32_t>(atom->AsDynamic()->mRefCnt)
                              : 1u) != 0) {
#else
    if (atom->IsDynamic() && atom->AsDynamic()->mRefCnt == 0) {
#endif
      i.Remove();
      nsDynamicAtom::Destroy(atom->AsDynamic());
      ++removedCount;
    }
#ifdef NS_FREE_PERMANENT_DATA
    else if (aKind == GCKind::Shutdown && PR_GetEnv("XPCOM_MEM_BLOAT_LOG")) {
      // Only report leaking atoms in leak-checking builds in a run where we
      // are checking for leaks, during shutdown. If something is anomalous,
      // then we'll assert later in this function.
      nsAutoCString name;
      atom->ToUTF8String(name);
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_at2_is_first_leak(nonZeroRefcountAtomsCount) != 0) {
#else
      if (nonZeroRefcountAtomsCount == 0) {
#endif
        nonZeroRefcountAtoms = std::move(name);
#ifdef MOZ_FIREBLOOD_GECKO
      } else if (fb_xpcom_at2_lt_leak_cap(nonZeroRefcountAtomsCount) != 0) {
#else
      } else if (nonZeroRefcountAtomsCount < 20) {
#endif
        nonZeroRefcountAtoms += ","_ns + name;
#ifdef MOZ_FIREBLOOD_GECKO
      } else if (fb_xpcom_at2_eq_leak_cap(nonZeroRefcountAtomsCount) != 0) {
#else
      } else if (nonZeroRefcountAtomsCount == 20) {
#endif
        nonZeroRefcountAtoms += ",..."_ns;
      }
      nonZeroRefcountAtomsCount++;
    }
#endif
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_at2_has_leak_cnt(nonZeroRefcountAtomsCount) != 0) {
#else
  if (nonZeroRefcountAtomsCount) {
#endif
    nsPrintfCString msg("%d dynamic atom(s) with non-zero refcount: %s",
                        nonZeroRefcountAtomsCount, nonZeroRefcountAtoms.get());
    NS_ASSERTION(nonZeroRefcountAtomsCount == 0, msg.get());
  }

#ifdef MOZ_FIREBLOOD_GECKO
  nsDynamicAtom::gUnusedAtomCount = fb_xpcom_at2_sub_removed(
      static_cast<int32_t>(nsDynamicAtom::gUnusedAtomCount), removedCount);
#else
  nsDynamicAtom::gUnusedAtomCount -= removedCount;
#endif
}

void nsDynamicAtom::ScheduleAtomTableGC() {
  MOZ_ASSERT(gAtomTable);
  static Atomic<bool, Relaxed> sScheduled;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_at2_already_sched(sScheduled.exchange(true) ? 1 : 0) != 0) {
#else
  if (sScheduled.exchange(true)) {
#endif
    return;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_at2_past_shutdown(
          AppShutdown::IsInOrBeyond(ShutdownPhase::XPCOMShutdownThreads) ? 1
                                                                         : 0) !=
      0) {
#else
  if (AppShutdown::IsInOrBeyond(ShutdownPhase::XPCOMShutdownThreads)) {
#endif
    // If we're during shutdown, just don't do anything, NS_ShutdownAtomTable
    // will GC if needed.
    return;
  }
  DebugOnly<nsresult> rv =
      NS_DispatchToMainThread(NS_NewRunnableFunction("nsAtomTable::GC", []() {
        sScheduled = false;
#ifdef MOZ_FIREBLOOD_GECKO
        if (MOZ_LIKELY(fb_xpcom_at2_has_table(gAtomTable ? 1 : 0) != 0)) {
#else
        if (MOZ_LIKELY(gAtomTable)) {
#endif
          gAtomTable->GC(GCKind::RegularOperation);
        }
      }));
  MOZ_ASSERT(NS_SUCCEEDED(rv));
}

//----------------------------------------------------------------------

// Have the static atoms been inserted into the table?
static bool gStaticAtomsDone = false;

void NS_InitAtomTable() {
  MOZ_ASSERT(NS_IsMainThread());
  MOZ_ASSERT(!gAtomTable);

  // We register static atoms immediately so they're available for use as early
  // as possible.
  gAtomTable = new nsAtomTable();
  gAtomTable->RegisterStaticAtoms(nsGkAtoms::detail::gGkAtoms.mAtoms,
                                  nsGkAtoms::kStaticAtomCount);
  gStaticAtomsDone = true;
}

void NS_ShutdownAtomTable() {
  MOZ_ASSERT(NS_IsMainThread());
  MOZ_ASSERT(gAtomTable);

#ifdef NS_FREE_PERMANENT_DATA
  // Do a final GC to satisfy leak checking. We skip this step in release
  // builds.
  gAtomTable->GC(GCKind::Shutdown);
#endif

  delete gAtomTable;
  gAtomTable = nullptr;
}

void NS_AddSizeOfAtoms(MallocSizeOf aMallocSizeOf, AtomsSizes& aSizes) {
  MOZ_ASSERT(NS_IsMainThread());
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->AddSizeOfIncludingThis(aMallocSizeOf, aSizes);
}

void nsAtomSubTable::AddSizeOfExcludingThisLocked(MallocSizeOf aMallocSizeOf,
                                                  AtomsSizes& aSizes) {
  aSizes.mTable += mTable.ShallowSizeOfExcludingThis(aMallocSizeOf);
  for (auto iter = mTable.Iter(); !iter.Done(); iter.Next()) {
    iter.Get()->mAtom->AddSizeOfIncludingThis(aMallocSizeOf, aSizes);
  }
}

void nsAtomTable::RegisterStaticAtoms(const nsStaticAtom* aAtoms,
                                      size_t aAtomsLen) {
  MOZ_ASSERT(NS_IsMainThread());
  MOZ_RELEASE_ASSERT(!gStaticAtomsDone, "Static atom insertion is finished!");

  for (uint32_t i = 0; i < aAtomsLen; ++i) {
    const nsStaticAtom* atom = &aAtoms[i];
    MOZ_ASSERT(IsAsciiNullTerminated(atom->String()));
    MOZ_ASSERT(NS_strlen(atom->String()) == atom->GetLength());
    MOZ_ASSERT(
        atom->IsAsciiLowercase() ==
        nsAtom::ComputeIsAsciiLowercase(atom->String(), atom->GetLength()));

    // This assertion ensures the static atom's precomputed hash value matches
    // what would be computed by mozilla::HashString(aStr), which is what we use
    // when atomizing strings. We compute this hash in Atom.py.
    MOZ_ASSERT(HashString(atom->String(), atom->GetLength()) == atom->hash());

    AtomTableKey key(atom);
    nsAtomSubTable& table = SelectSubTable(key);
    AutoWriteLock lock(table.mLock);
    AtomTableEntry* he = table.Add(key);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_at2_has_atom(he->mAtom ? 1 : 0) != 0) {
#else
    if (he->mAtom) {
#endif
      // There are two ways we could get here.
      // - Register two static atoms with the same string.
      // - Create a dynamic atom and then register a static atom with the same
      //   string while the dynamic atom is alive.
      // Both cases can cause subtle bugs, and are disallowed. We're
      // programming in C++ here, not Smalltalk.
      nsAutoCString name;
      he->mAtom->ToUTF8String(name);
      MOZ_CRASH_UNSAFE_PRINTF("Atom for '%s' already exists", name.get());
    }
    he->mAtom = const_cast<nsStaticAtom*>(atom);
  }
}

already_AddRefed<nsAtom> NS_Atomize(const char* aUTF8String) {
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->Atomize(nsDependentCString(aUTF8String));
}

already_AddRefed<nsAtom> nsAtomTable::Atomize(const nsACString& aUTF8String) {
  AtomTableKey key(aUTF8String.Data(), aUTF8String.Length());
  return GetOrInsert(aUTF8String, key);
}

already_AddRefed<nsAtom> nsAtomTable::GetOrInsert(const nsACString& aUTF8String,
                                                  AtomTableKey& aKey) {
  MOZ_ASSERT(aKey.mUTF8String == aUTF8String.Data());
  nsAtomSubTable& table = SelectSubTable(aKey);
  {
    AutoReadLock lock(table.mLock);
    AtomTableEntry* he = table.Search(aKey);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_at2_has_entry(he != nullptr ? 1 : 0) != 0) {
#else
    if (he) {
#endif
      return do_AddRef(he->mAtom);
    }
  }

  AutoWriteLock lock(table.mLock);
  AtomTableEntry* he = table.Add(aKey);

  if (he->mAtom) {
    return do_AddRef(he->mAtom);
  }

  nsString str;
  CopyUTF8toUTF16(aUTF8String, str);
  MOZ_ASSERT(str.GetStringBuffer(), "Should create a string buffer");
  RefPtr<nsAtom> atom = dont_AddRef(nsDynamicAtom::Create(str, aKey.mHash));

  he->mAtom = atom;

  return atom.forget();
}

already_AddRefed<nsAtom> NS_Atomize(const nsACString& aUTF8String) {
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->Atomize(aUTF8String);
}

already_AddRefed<nsAtom> NS_Atomize(const char16_t* aUTF16String) {
  return NS_Atomize(nsDependentString(aUTF16String));
}

already_AddRefed<nsAtom> nsAtomTable::Atomize(const nsAString& aUTF16String,
                                              uint32_t aHash) {
  AtomTableKey key(aUTF16String.Data(), aUTF16String.Length(), aHash);
  return GetOrInsert(aUTF16String, key);
}

already_AddRefed<nsAtom> NS_Atomize(const nsAString& aUTF16String,
                                    uint32_t aKnownHash) {
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->Atomize(aUTF16String, aKnownHash);
}

already_AddRefed<nsAtom> NS_Atomize(const nsAString& aUTF16String) {
  return NS_Atomize(aUTF16String, HashString(aUTF16String));
}

already_AddRefed<nsAtom> nsAtomTable::GetOrInsert(const nsAString& aUTF16String,
                                                  AtomTableKey& aKey) {
  nsAtomSubTable& table = SelectSubTable(aKey);
  {
    AutoReadLock lock(table.mLock);
    AtomTableEntry* he = table.Search(aKey);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_at2_has_entry(he != nullptr ? 1 : 0) != 0) {
#else
    if (he) {
#endif
      return do_AddRef(he->mAtom);
    }
  }

  AutoWriteLock lock(table.mLock);
  AtomTableEntry* he = table.Add(aKey);
  if (he->mAtom) {
    return do_AddRef(he->mAtom);
  }
  RefPtr<nsAtom> newAtom =
      dont_AddRef(nsDynamicAtom::Create(aUTF16String, aKey.mHash));
  he->mAtom = newAtom;
  return newAtom.forget();
}

already_AddRefed<nsAtom> nsAtomTable::AtomizeMainThread(
    const nsAString& aUTF16String) {
  MOZ_ASSERT(NS_IsMainThread());

  size_t length = aUTF16String.Length();
  const char16_t* str = aUTF16String.Data();

  auto sig = ShortAtomCache::TryMakeSignature(str, length);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_at2_has_sig(static_cast<bool>(sig) ? 1 : 0) != 0) {
#else
  if (sig) {
#endif
    nsAtom* cached = sShortAtomCache.Lookup(sig);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_at2_has_cached(cached != nullptr ? 1 : 0) != 0) {
#else
    if (cached) {
#endif
      return do_AddRef(cached);
    }
    AtomTableKey key(str, length);
    RefPtr<nsAtom> retVal = GetOrInsert(aUTF16String, key);
    sShortAtomCache.Put(sig, retVal);
    return retVal.forget();
  }

  AtomTableKey key(str, length);
  RefPtr<nsAtom> retVal;
  auto p = sRecentlyUsedMainThreadAtoms.Lookup(key);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_at2_is_recent_hit(static_cast<bool>(p) ? 1 : 0) != 0) {
#else
  if (p) {
#endif
    retVal = p.Data();
  } else {
    retVal = GetOrInsert(aUTF16String, key);
    p.Set(retVal);
  }
  return retVal.forget();
}

already_AddRefed<nsAtom> NS_AtomizeMainThread(const nsAString& aUTF16String) {
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->AtomizeMainThread(aUTF16String);
}

already_AddRefed<nsAtom> nsAtomTable::AtomizeMainThread(
    const nsACString& aUTF8String) {
  MOZ_ASSERT(NS_IsMainThread());

  size_t length = aUTF8String.Length();
  const char* str = aUTF8String.Data();

  if (auto sig = ShortAtomCache::TryMakeSignature(str, length)) {
    if (nsAtom* cached = sShortAtomCache.Lookup(sig)) {
      return do_AddRef(cached);
    }
    RefPtr<nsAtom> retVal = Atomize(aUTF8String);
    sShortAtomCache.Put(sig, retVal);
    return retVal.forget();
  }

  AtomTableKey key(str, length);
  RefPtr<nsAtom> retVal;
  auto p = sRecentlyUsedMainThreadAtoms.Lookup(key);
  if (p) {
    retVal = p.Data();
  } else {
    retVal = GetOrInsert(aUTF8String, key);
    p.Set(retVal);
  }
  return retVal.forget();
}

already_AddRefed<nsAtom> NS_AtomizeMainThread(const nsACString& aUTF8String) {
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->AtomizeMainThread(aUTF8String);
}

nsrefcnt NS_GetNumberOfAtoms(void) {
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->RacySlowCount();
}

int32_t NS_GetUnusedAtomCount(void) { return nsDynamicAtom::gUnusedAtomCount; }

nsStaticAtom* NS_GetStaticAtom(const nsAString& aUTF16String) {
  MOZ_ASSERT(gStaticAtomsDone, "Static atom setup not yet done.");
  MOZ_ASSERT(gAtomTable);
  return gAtomTable->GetStaticAtom(aUTF16String);
}

nsStaticAtom* nsAtomTable::GetStaticAtom(const nsAString& aUTF16String) {
  AtomTableKey key(aUTF16String.Data(), aUTF16String.Length());
  nsAtomSubTable& table = SelectSubTable(key);
  AutoReadLock lock(table.mLock);
  AtomTableEntry* he = table.Search(key);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_xpcom_at2_is_static_entry(
             he != nullptr ? 1 : 0,
             (he && he->mAtom->IsStatic()) ? 1 : 0) != 0
             ? static_cast<nsStaticAtom*>(he->mAtom)
             : nullptr;
#else
  return he && he->mAtom->IsStatic() ? static_cast<nsStaticAtom*>(he->mAtom)
                                     : nullptr;
#endif
}

void ToLowerCaseASCII(RefPtr<nsAtom>& aAtom) {
  // Assume the common case is that the atom is already ASCII lowercase.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_at2_is_ascii_lower(aAtom->IsAsciiLowercase() ? 1 : 0) != 0) {
#else
  if (aAtom->IsAsciiLowercase()) {
#endif
    return;
  }

  nsAutoString lowercased;
  ToLowerCaseASCII(nsDependentAtomString(aAtom), lowercased);
  aAtom = NS_Atomize(lowercased);
}

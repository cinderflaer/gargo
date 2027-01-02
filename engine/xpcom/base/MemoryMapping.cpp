/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/MemoryMapping.h"

#include <fstream>
#include <sstream>
#include <string>

#include "mozilla/BinarySearch.h"
#include "mozilla/FileUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

namespace {
struct VMFlagString {
  const char* mName;
  const char* mPrettyName;
  VMFlag mFlag;
};

static const VMFlagString sVMFlagStrings[] = {
    // clang-format off
  {"ac", "Accountable",   VMFlag::Accountable},
  {"ar", "ArchSpecific",  VMFlag::ArchSpecific},
  {"dc", "NoFork",        VMFlag::NoFork},
  {"dd", "NoCore",        VMFlag::NoCore},
  {"de", "NoExpand",      VMFlag::NoExpand},
  {"dw", "DisabledWrite", VMFlag::DisabledWrite},
  {"ex", "Executable",    VMFlag::Executable},
  {"gd", "GrowsDown",     VMFlag::GrowsDown},
  {"hg", "HugePage",      VMFlag::HugePage},
  {"ht", "HugeTLB",       VMFlag::HugeTLB},
  {"io", "IO",            VMFlag::IO},
  {"lo", "Locked",        VMFlag::Locked},
  {"me", "MayExecute",    VMFlag::MayExecute},
  {"mg", "Mergeable",     VMFlag::Mergeable},
  {"mm", "MixedMap",      VMFlag::MixedMap},
  {"mr", "MayRead",       VMFlag::MayRead},
  {"ms", "MayShare",      VMFlag::MayShare},
  {"mw", "MayWrite",      VMFlag::MayWrite},
  {"nh", "NoHugePage",    VMFlag::NoHugePage},
  {"nl", "NonLinear",     VMFlag::NonLinear},
  {"nr", "NotReserved",   VMFlag::NotReserved},
  {"pf", "PurePFN",       VMFlag::PurePFN},
  {"rd", "Readable",      VMFlag::Readable},
  {"rr", "Random",        VMFlag::Random},
  {"sd", "SoftDirty",     VMFlag::SoftDirty},
  {"sh", "Shared",        VMFlag::Shared},
  {"sr", "Sequential",    VMFlag::Sequential},
  {"wr", "Writable",      VMFlag::Writable},
    // clang-format on
};
}  // anonymous namespace

constexpr size_t kVMFlags = size_t(-1);

// An array of known field names which may be present in an smaps file, and the
// offsets of the corresponding fields in a MemoryMapping class.
const MemoryMapping::Field MemoryMapping::sFields[] = {
    // clang-format off
  {"AnonHugePages",   offsetof(MemoryMapping, mAnonHugePages)},
  {"Anonymous",       offsetof(MemoryMapping, mAnonymous)},
  {"KernelPageSize",  offsetof(MemoryMapping, mKernelPageSize)},
  {"LazyFree",        offsetof(MemoryMapping, mLazyFree)},
  {"Locked",          offsetof(MemoryMapping, mLocked)},
  {"MMUPageSize",     offsetof(MemoryMapping, mMMUPageSize)},
  {"Private_Clean",   offsetof(MemoryMapping, mPrivate_Clean)},
  {"Private_Dirty",   offsetof(MemoryMapping, mPrivate_Dirty)},
  {"Private_Hugetlb", offsetof(MemoryMapping, mPrivate_Hugetlb)},
  {"Pss",             offsetof(MemoryMapping, mPss)},
  {"Referenced",      offsetof(MemoryMapping, mReferenced)},
  {"Rss",             offsetof(MemoryMapping, mRss)},
  {"Shared_Clean",    offsetof(MemoryMapping, mShared_Clean)},
  {"Shared_Dirty",    offsetof(MemoryMapping, mShared_Dirty)},
  {"Shared_Hugetlb",  offsetof(MemoryMapping, mShared_Hugetlb)},
  {"ShmemPmdMapped",  offsetof(MemoryMapping, mShmemPmdMapped)},
  {"Size",            offsetof(MemoryMapping, mSize)},
  {"Swap",            offsetof(MemoryMapping, mSwap)},
  {"SwapPss",         offsetof(MemoryMapping, mSwapPss)},
  // VmFlags is a special case. It contains an array of flag strings, which
  // describe attributes of the mapping, rather than a mapping size. We include
  // it in this array to aid in parsing, but give it a separate sentinel value,
  // and treat it specially.
  {"VmFlags",         kVMFlags},
    // clang-format on
};

#ifndef MOZ_FIREBLOOD_GECKO
template <typename T, int n>
const T* FindEntry(const char* aName, const T (&aEntries)[n]) {
  size_t index;
  if (BinarySearchIf(
          aEntries, 0, n,
          [&](const T& aEntry) { return strcmp(aName, aEntry.mName); },
          &index)) {
    return &aEntries[index];
  }
  return nullptr;
}
#endif

using Perm = MemoryMapping::Perm;
using PermSet = MemoryMapping::PermSet;

nsresult GetMemoryMappings(nsTArray<MemoryMapping>& aMappings, pid_t aPid) {
  std::ifstream stream;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_mmap2_is_self_pid(static_cast<int32_t>(aPid)) != 0u) {
#else
  if (aPid == 0) {
#endif
    stream.open("/proc/self/smaps");
  } else {
    std::ostringstream path;
    path << "/proc/" << aPid << "/smaps" << std::ends;
    stream.open(path.str());
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_mmap2_stream_failed(stream.fail() ? 1u : 0u) != 0u) {
#else
  if (stream.fail()) {
#endif
    return NS_ERROR_FAILURE;
  }

  MemoryMapping* current = nullptr;
  std::string line;
  while (std::getline(stream, line)) {
    size_t start, end, offset;
    char flags[4] = "---";
    char name[512];

    name[0] = 0;

    // clang-format off
    // Match the start of an entry. A typical line looks something like:
    //
    // 1487118a7000-148711a5a000 r-xp 00000000 103:03 54004561                  /usr/lib/libc-2.27.so
    // clang-format on
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_mmap2_sscanf_ok(
            sscanf(line.c_str(), "%zx-%zx %4c %zx %*u:%*u %*u %511s\n", &start,
                   &end, flags, &offset, name)) != 0u) {
#else
    if (sscanf(line.c_str(), "%zx-%zx %4c %zx %*u:%*u %*u %511s\n", &start,
               &end, flags, &offset, name) >= 4) {
#endif
      PermSet perms;
#ifdef MOZ_FIREBLOOD_GECKO
      const uint32_t permBits = fb_xpcom_smaps_perms_bits(
          static_cast<uint8_t>(flags[0]), static_cast<uint8_t>(flags[1]),
          static_cast<uint8_t>(flags[2]), static_cast<uint8_t>(flags[3]));
      if (permBits & 1u) {
        perms += Perm::Read;
      }
      if (permBits & 2u) {
        perms += Perm::Write;
      }
      if (permBits & 4u) {
        perms += Perm::Execute;
      }
      if (permBits & 16u) {
        perms += Perm::Private;
      } else if (permBits & 8u) {
        perms += Perm::Shared;
      }
#else
      if (flags[0] == 'r') {
        perms += Perm::Read;
      }
      if (flags[1] == 'w') {
        perms += Perm::Write;
      }
      if (flags[2] == 'x') {
        perms += Perm::Execute;
      }
      if (flags[3] == 'p') {
        perms += Perm::Private;
      } else if (flags[3] == 's') {
        perms += Perm::Shared;
      }
#endif

      current = aMappings.AppendElement(
          MemoryMapping{start, end, perms, offset, name});
      continue;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_mmap2_has_current(current ? 1u : 0u) == 0u) {
#else
    if (!current) {
#endif
      continue;
    }

    char* savePtr;
    char* fieldName = strtok_r(line.data(), ":", &savePtr);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_mmap2_has_field_name(fieldName ? 1u : 0u) == 0u) {
#else
    if (!fieldName) {
#endif
      continue;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    const int32_t fieldIdx = fb_xpcom_smaps_field_index(
        reinterpret_cast<const uint8_t*>(fieldName),
        static_cast<uint64_t>(strlen(fieldName)));
    auto* field = (fb_xpcom_mmap2_is_field_found(fieldIdx) != 0u)
                      ? &MemoryMapping::sFields[fieldIdx]
                      : nullptr;
#else
    auto* field = FindEntry(fieldName, MemoryMapping::sFields);
#endif
    if (!field) {
      continue;
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_mmap2_is_vmflags(static_cast<uint64_t>(field->mOffset),
                                  static_cast<uint64_t>(kVMFlags)) != 0u) {
#else
    if (field->mOffset == kVMFlags) {
#endif
      while (char* flagName = strtok_r(nullptr, " \n", &savePtr)) {
#ifdef MOZ_FIREBLOOD_GECKO
        const int32_t flagIdx =
            (fb_xpcom_mmap2_is_two_char(static_cast<uint8_t>(flagName[0]),
                                        static_cast<uint8_t>(flagName[1]),
                                        static_cast<uint8_t>(flagName[2])) !=
             0u)
                ? fb_xpcom_vmflag_index(static_cast<uint8_t>(flagName[0]),
                                        static_cast<uint8_t>(flagName[1]))
                : -1;
        auto* flag = (flagIdx >= 0) ? &sVMFlagStrings[flagIdx] : nullptr;
#else
        auto* flag = FindEntry(flagName, sVMFlagStrings);
#endif
        if (flag) {
          current->mFlags += flag->mFlag;
        }
      }
      continue;
    }

    const char* rest = strtok_r(nullptr, "\n", &savePtr);
    if (!rest) {
      continue;
    }

    size_t value;
    if (sscanf(rest, "%zd kB", &value) > 0) {
#ifdef MOZ_FIREBLOOD_GECKO
      current->ValueForField(*field) =
          static_cast<size_t>(fb_xpcom_mmap2_kb_to_bytes(value));
#else
      current->ValueForField(*field) = value * 1024;
#endif
    }
  }

  return NS_OK;
}

void MemoryMapping::Dump(nsACString& aOut) const {
  aOut.AppendPrintf("%zx-%zx Size: %zu Offset: %zx %s\n", mStart, mEnd,
                    mEnd - mStart, mOffset, mName.get());

  for (auto& field : MemoryMapping::sFields) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_mmap2_dump_in_struct(static_cast<uint64_t>(field.mOffset),
                                      static_cast<uint64_t>(sizeof(*this))) !=
        0u) {
#else
    if (field.mOffset < sizeof(*this)) {
#endif
      aOut.AppendPrintf("  %s: %zd\n", field.mName, ValueForField(field));
    }
  }

  aOut.AppendPrintf("  Flags: %x\n", mFlags.serialize());
  for (auto& flag : sVMFlagStrings) {
    if (mFlags.contains(flag.mFlag)) {
      aOut.AppendPrintf("       : %s %s\n", flag.mName, flag.mPrettyName);
    }
  }
}

}  // namespace mozilla

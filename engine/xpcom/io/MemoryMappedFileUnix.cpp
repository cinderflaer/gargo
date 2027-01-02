/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "MemoryMappedFile.h"

// sys/types.h *must* appear before mman.h on some systems.
// clang-format off
#include <sys/types.h>
// clang-format on
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "private/pprio.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

MemoryMappedFile MemoryMappedFile::OpenRaw(FileHandle aFD, size_t aMaxSize) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_mmf_fd_neg(aFD) != 0u) {
    return {};
  }

  struct stat st;
  // Stat the file, check type, and validate size.
  const int statRc = fstat(aFD, &st);
  if (fb_xpcom_mmf_stat_bad(statRc, (statRc == 0 && S_ISREG(st.st_mode)) ? 1u : 0u,
                            static_cast<int64_t>(st.st_size),
                            static_cast<uint64_t>(aMaxSize)) != 0u) {
    return {};
  }

  const size_t size = st.st_size;
  // Zero-size needs special handling.
  if (fb_xpcom_mmf_size_zero(static_cast<uint64_t>(size)) != 0u) {
    return Empty();
  }
  const void* data = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, aFD, 0);
  // mmap returns MAP_FAILED (usually -1) on failure, not NULL.
  if (fb_xpcom_mmf_map_ok(data != MAP_FAILED ? 1u : 0u) != 0u) {
    return MemoryMappedFile(data, size);
  }
#else
  if (aFD < 0) {
    return {};
  }

  struct stat st;
  // Stat the file, check type, and validate size.
  if (fstat(aFD, &st) != 0 || !S_ISREG(st.st_mode) ||
      st.st_size < 0 ||  // off_t is signed.
      static_cast<uint64_t>(st.st_size) > static_cast<uint64_t>(aMaxSize)) {
    return {};
  }

  const size_t size = st.st_size;
  // Zero-size needs special handling.
  if (size == 0) {
    return Empty();
  }
  const void* data = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, aFD, 0);
  // mmap returns MAP_FAILED (usually -1) on failure, not NULL.
  if (data != MAP_FAILED) {
    return MemoryMappedFile(data, size);
  }
#endif
  return {};
}

MemoryMappedFile MemoryMappedFile::Open(PRFileDesc* aPRFile, size_t aMaxSize) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_mmf_has_prfile(aPRFile ? 1u : 0u) == 0u) {
#else
  if (!aPRFile) {
#endif
    return {};
  }
  const int fd = PR_FileDesc2NativeHandle(aPRFile);
  return OpenRaw(fd, aMaxSize);
}

void MemoryMappedFile::Unmap() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_mmf_has_map_size(static_cast<uint64_t>(mSize)) != 0u) {
    munmap((void*)mData, mSize);
  }
  mSize = static_cast<size_t>(fb_xpcom_mmf_zero_size());
#else
  if (mSize) {
    munmap((void*)mData, mSize);
  }
  mSize = 0;
#endif
  mData = nullptr;
}

}  // namespace mozilla

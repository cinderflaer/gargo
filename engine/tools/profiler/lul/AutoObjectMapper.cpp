/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include <sys/mman.h>
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>

#include "mozilla/Assertions.h"
#include "mozilla/Sprintf.h"

#include "mozilla/ProfilerPlatformMacros.h"
#include "AutoObjectMapper.h"

// A helper function for creating failure error messages in
// AutoObjectMapper*::Map.
static void failedToMessage(void (*aLog)(const char*), const char* aHowFailed,
                            std::string aFileName) {
  char buf[300];
  SprintfLiteral(buf, "AutoObjectMapper::Map: Failed to %s \'%s\'", aHowFailed,
                 aFileName.c_str());
  buf[sizeof(buf) - 1] = 0;
  aLog(buf);
}

AutoObjectMapperPOSIX::AutoObjectMapperPOSIX(void (*aLog)(const char*))
    : mImage(nullptr), mSize(0), mLog(aLog), mIsMapped(false) {}

AutoObjectMapperPOSIX::~AutoObjectMapperPOSIX() {
  if (!mIsMapped) {
    // There's nothing to do.
    MOZ_ASSERT(!mImage);
#ifdef MOZ_FIREBLOOD_GECKO
    MOZ_ASSERT(fb_mod_lul_unmapped_size_ok(static_cast<uint64_t>(mSize)) != 0);
#else
    MOZ_ASSERT(mSize == 0);
#endif
    return;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_mod_lul_mapped_size_ok(static_cast<uint64_t>(mSize)) != 0);
#else
  MOZ_ASSERT(mSize > 0);
#endif
  // The following assertion doesn't necessarily have to be true,
  // but we assume (reasonably enough) that no mmap facility would
  // be crazy enough to map anything at page zero.
  MOZ_ASSERT(mImage);
  munmap(mImage, mSize);
}

bool AutoObjectMapperPOSIX::Map(/*OUT*/ void** start, /*OUT*/ size_t* length,
                                std::string fileName, uint64_t offset) {
  MOZ_ASSERT(!mIsMapped);

  int fd = open(fileName.c_str(), O_RDONLY);
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_aom_fd_invalid(static_cast<int32_t>(fd)) != 0) {
  #else
  if (fd == -1) {
  #endif
    failedToMessage(mLog, "open", fileName);
    return false;
  }

  struct stat st;
  int err = fstat(fd, &st);
  size_t sz = (err == 0) ? st.st_size : 0;
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_aom_bad_stat_range(static_cast<int32_t>(err), static_cast<uint64_t>(sz), static_cast<uint64_t>(offset)) != 0) {
  #else
  if (err != 0 || sz == 0 || offset >= sz) {
  #endif
    failedToMessage(mLog, "fstat", fileName);
    close(fd);
    return false;
  }

  size_t mapSize = sz - offset;
  void* image = mmap(nullptr, mapSize, PROT_READ, MAP_SHARED, fd, offset);
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_aom_map_failed(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(image)), static_cast<uint64_t>(reinterpret_cast<uintptr_t>(MAP_FAILED))) != 0) {
  #else
  if (image == MAP_FAILED) {
  #endif
    failedToMessage(mLog, "mmap", fileName);
    close(fd);
    return false;
  }

  close(fd);
  mIsMapped = true;
  mImage = *start = image;
  mSize = *length = mapSize;
  return true;
}

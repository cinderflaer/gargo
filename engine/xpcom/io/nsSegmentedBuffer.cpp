/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsSegmentedBuffer.h"

#include "nsNetCID.h"
#include "nsServiceManagerUtils.h"
#include "nsThreadUtils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

static constexpr uint32_t kSegmentedBufferFreeOMTThreshold = 128;

nsresult nsSegmentedBuffer::Init(uint32_t aSegmentSize) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_segbuf_already_init(mSegmentArrayCount) != 0u) {
#else
  if (mSegmentArrayCount != 0) {
#endif
    return NS_ERROR_FAILURE;  // initialized more than once
  }
  mSegmentSize = aSegmentSize;
  mSegmentArrayCount = NS_SEGMENTARRAY_INITIAL_COUNT;
  return NS_OK;
}

char* nsSegmentedBuffer::AppendNewSegment(
    mozilla::UniqueFreePtr<char> aSegment) {
  if (!mSegmentArray) {
#ifdef MOZ_FIREBLOOD_GECKO
    uint32_t bytes = fb_xpcom_segbuf_init_bytes(mSegmentArrayCount, sizeof(char*));
#else
    uint32_t bytes = mSegmentArrayCount * sizeof(char*);
#endif
    mSegmentArray = (char**)moz_xmalloc(bytes);
    memset(mSegmentArray, 0, bytes);
  }

  if (IsFull()) {
#ifdef MOZ_FIREBLOOD_GECKO
    const uint32_t fbBytes =
        fb_xpcom_segbuf_grow_bytes(mSegmentArrayCount, sizeof(char*));
    if (fbBytes == 0) {
      return nullptr;
    }
    mozilla::CheckedInt<uint32_t> newArraySize = mSegmentArrayCount * 2;
    mozilla::CheckedInt<uint32_t> bytes = fbBytes;
#else
    mozilla::CheckedInt<uint32_t> newArraySize =
        mozilla::CheckedInt<uint32_t>(mSegmentArrayCount) * 2;
    mozilla::CheckedInt<uint32_t> bytes = newArraySize * sizeof(char*);
    if (!bytes.isValid()) {
      return nullptr;
    }
#endif

    mSegmentArray = (char**)moz_xrealloc(mSegmentArray, bytes.value());
    // copy wrapped content to new extension
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_segbuf_is_wrapped(mFirstSegmentIndex, mLastSegmentIndex) != 0u) {
#else
    if (mFirstSegmentIndex > mLastSegmentIndex) {
#endif
      // deal with wrap around case
      std::copy(mSegmentArray, mSegmentArray + mLastSegmentIndex,
                mSegmentArray + mSegmentArrayCount);
      std::fill(mSegmentArray, mSegmentArray + mLastSegmentIndex, nullptr);
      mLastSegmentIndex += mSegmentArrayCount;
    }
    std::fill(mSegmentArray + mLastSegmentIndex,
              mSegmentArray + newArraySize.value(), nullptr);
    mSegmentArrayCount = newArraySize.value();
  }

  char* seg = aSegment ? aSegment.release() : (char*)malloc(mSegmentSize);
  if (!seg) {
    return nullptr;
  }
  mSegmentArray[mLastSegmentIndex] = seg;
  mLastSegmentIndex = ModSegArraySize(mLastSegmentIndex + 1);
  return seg;
}

mozilla::UniqueFreePtr<char> nsSegmentedBuffer::PopFirstSegment() {
  NS_ASSERTION(mSegmentArray[mFirstSegmentIndex] != nullptr,
               "deleting bad segment");
  mozilla::UniqueFreePtr<char> segment(mSegmentArray[mFirstSegmentIndex]);
  mSegmentArray[mFirstSegmentIndex] = nullptr;
  int32_t last = ModSegArraySize(mLastSegmentIndex - 1);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_segbuf_is_single_elem(mFirstSegmentIndex, last) != 0u) {
#else
  if (mFirstSegmentIndex == last) {
#endif
    mLastSegmentIndex = last;
  } else {
    mFirstSegmentIndex = ModSegArraySize(mFirstSegmentIndex + 1);
  }
  return segment;
}

mozilla::UniqueFreePtr<char> nsSegmentedBuffer::PopLastSegment() {
  int32_t last = ModSegArraySize(mLastSegmentIndex - 1);
  NS_ASSERTION(mSegmentArray[last] != nullptr, "deleting bad segment");
  mozilla::UniqueFreePtr<char> segment(mSegmentArray[last]);
  mSegmentArray[last] = nullptr;
  mLastSegmentIndex = last;
  return segment;
}

bool nsSegmentedBuffer::ReallocLastSegment(size_t aNewSize) {
  int32_t last = ModSegArraySize(mLastSegmentIndex - 1);
  NS_ASSERTION(mSegmentArray[last] != nullptr, "realloc'ing bad segment");
  char* newSegment = (char*)realloc(mSegmentArray[last], aNewSize);
  if (newSegment) {
    mSegmentArray[last] = newSegment;
    return true;
  }
  return false;
}

void nsSegmentedBuffer::Clear() {
  // Clear out the buffer's members back to their initial state.
  uint32_t arrayCount =
      std::exchange(mSegmentArrayCount, NS_SEGMENTARRAY_INITIAL_COUNT);
  char** segmentArray = std::exchange(mSegmentArray, nullptr);
  mFirstSegmentIndex = mLastSegmentIndex = 0;

  auto freeSegmentArray = [arrayCount, segmentArray]() {
    for (uint32_t i = 0; i < arrayCount; ++i) {
      if (segmentArray[i]) {
        free(segmentArray[i]);
      }
    }
    free(segmentArray);
  };

  if (segmentArray) {
    // If we have a small number of entries, free them synchronously. In some
    // rare cases, `nsSegmentedBuffer` may be gigantic, in which case it should
    // be freed async in a background task to avoid janking this thread.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_segbuf_free_sync(arrayCount, kSegmentedBufferFreeOMTThreshold) != 0u ||
#else
    if (arrayCount < kSegmentedBufferFreeOMTThreshold ||
#endif
        NS_FAILED(NS_DispatchBackgroundTask(NS_NewRunnableFunction(
            "nsSegmentedBuffer::Clear", freeSegmentArray)))) {
      freeSegmentArray();
    }
  }
}

////////////////////////////////////////////////////////////////////////////////

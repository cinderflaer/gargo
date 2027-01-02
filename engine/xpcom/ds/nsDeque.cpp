/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsDeque.h"

#include <string.h>

#include "mozilla/CheckedInt.h"
#include "nsISupportsImpl.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#define modulus(x, y) ((x) % (y))

namespace mozilla {
namespace detail {

/**
 * Standard constructor
 * @param deallocator, called by Erase and ~nsDequeBase
 */
nsDequeBase::nsDequeBase() {
  MOZ_COUNT_CTOR(nsDequeBase);
  mOrigin = mSize = 0;
  mData = mBuffer;  // don't allocate space until you must
  mCapacity = sizeof(mBuffer) / sizeof(mBuffer[0]);
  memset(mData, 0, mCapacity * sizeof(mBuffer[0]));
}

/**
 * Destructor
 */
nsDequeBase::~nsDequeBase() {
  MOZ_COUNT_DTOR(nsDequeBase);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_deq2_has_buf(mData ? 1u : 0u, (mData != mBuffer) ? 1u : 0u) !=
      0u) {
#else
  if (mData && mData != mBuffer) {
#endif
    free(mData);
  }
  mData = nullptr;
}

size_t nsDequeBase::SizeOfExcludingThis(
    mozilla::MallocSizeOf aMallocSizeOf) const {
  size_t size = 0;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_deq2_is_heap((mData != mBuffer) ? 1u : 0u) != 0u) {
#else
  if (mData != mBuffer) {
#endif
    size += aMallocSizeOf(mData);
  }

  return size;
}

/**
 * Remove all items from container without destroying them.
 */
void nsDequeBase::Empty() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_deq2_empty_needed(static_cast<uint64_t>(mSize),
                                 mData ? 1u : 0u) != 0u) {
#else
  if (mSize && mData) {
#endif
    memset(mData, 0, mCapacity * sizeof(*mData));
  }
  mSize = 0;
  mOrigin = 0;
}

/**
 * This method quadruples the size of the deque
 * Elements in the deque are resequenced so that elements
 * in the deque are stored sequentially
 *
 * @return  whether growing succeeded
 */
bool nsDequeBase::GrowCapacity() {
#ifdef MOZ_FIREBLOOD_GECKO
  uint64_t fbBytes = fb_xpcom_deque_grow_bytes(mCapacity, sizeof(void*));
  NS_ASSERTION(fb_xpcom_deq2_grow_zero(fbBytes) == 0u, "Overflow");
  if (fb_xpcom_deq2_grow_zero(fbBytes) != 0u) {
    return false;
  }
  mozilla::CheckedInt<size_t> newCapacity = mCapacity * 4;
  mozilla::CheckedInt<size_t> newByteSize = static_cast<size_t>(fbBytes);
#else
  mozilla::CheckedInt<size_t> newCapacity = mCapacity;
  newCapacity *= 4;

  NS_ASSERTION(newCapacity.isValid(), "Overflow");
  if (!newCapacity.isValid()) {
    return false;
  }

  // Sanity check the new byte size.
  mozilla::CheckedInt<size_t> newByteSize = newCapacity;
  newByteSize *= sizeof(void*);

  NS_ASSERTION(newByteSize.isValid(), "Overflow");
  if (!newByteSize.isValid()) {
    return false;
  }
#endif

  void** temp = (void**)malloc(newByteSize.value());
  if (!temp) {
    return false;
  }

  // Here's the interesting part: You can't just move the elements
  // directly (in situ) from the old buffer to the new one.
  // Since capacity has changed, the old origin doesn't make
  // sense anymore. It's better to resequence the elements now.

  void** temp_next = std::copy(mData + mOrigin, mData + mCapacity, temp);
  std::copy(mData, mData + mOrigin, temp_next);

  if (mData != mBuffer) {
    free(mData);
  }

  mCapacity = newCapacity.value();
  mOrigin = 0;  // now realign the origin...
  mData = temp;

  return true;
}

/**
 * This method adds an item to the end of the deque.
 * This operation has the potential to cause the
 * underlying buffer to resize.
 *
 * @param   aItem: new item to be added to deque
 */
bool nsDequeBase::Push(void* aItem, const fallible_t&) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_deq2_is_full(static_cast<uint64_t>(mSize),
                            static_cast<uint64_t>(mCapacity)) != 0u &&
      !GrowCapacity()) {
#else
  if (mSize == mCapacity && !GrowCapacity()) {
#endif
    return false;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  mData[fb_xpcom_deque_wrap_idx(mOrigin, mSize, mCapacity)] = aItem;
  mSize = static_cast<size_t>(
      fb_xpcom_deq2_inc_size(static_cast<uint64_t>(mSize)));
#else
  mData[modulus(mOrigin + mSize, mCapacity)] = aItem;
  mSize++;
#endif
  return true;
}

/**
 * This method adds an item to the front of the deque.
 * This operation has the potential to cause the
 * underlying buffer to resize.
 *
 * --Commments for GrowCapacity() case
 * We've grown and shifted which means that the old
 * final element in the deque is now the first element
 * in the deque.  This is temporary.
 * We haven't inserted the new element at the front.
 *
 * To continue with the idea of having the front at zero
 * after a grow, we move the old final item (which through
 * the voodoo of mOrigin-- is now the first) to its final
 * position which is conveniently the old length.
 *
 * Note that this case only happens when the deque is full.
 * [And that pieces of this magic only work if the deque is full.]
 * picture:
 *   [ABCDEFGH] @[mOrigin:3]:D.
 * Task: PushFront("Z")
 * shift mOrigin so, @[mOrigin:2]:C
 * stretch and rearrange: (mOrigin:0)
 *   [CDEFGHAB ________ ________ ________]
 * copy: (The second C is currently out of bounds)
 *   [CDEFGHAB C_______ ________ ________]
 * later we will insert Z:
 *   [ZDEFGHAB C_______ ________ ________]
 * and increment size: 9. (C is no longer out of bounds)
 * --
 * @param   aItem: new item to be added to deque
 */
bool nsDequeBase::PushFront(void* aItem, const fallible_t&) {
#ifdef MOZ_FIREBLOOD_GECKO
  mOrigin = static_cast<size_t>(fb_xpcom_deque_prev_origin(mOrigin, mCapacity));
#else
  if (mOrigin == 0) {
    mOrigin = mCapacity - 1;
  } else {
    mOrigin--;
  }
#endif

  if (mSize == mCapacity) {
    if (!GrowCapacity()) {
      return false;
    }
    /* Comments explaining this are above*/
    mData[mSize] = mData[mOrigin];
  }
  mData[mOrigin] = aItem;
  mSize++;
  return true;
}

/**
 * Remove and return the last item in the container.
 *
 * @return  ptr to last item in container
 */
void* nsDequeBase::Pop() {
  void* result = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_deq2_has_size(static_cast<uint64_t>(mSize)) != 0u) {
    mSize = static_cast<size_t>(
        fb_xpcom_deq2_dec_size(static_cast<uint64_t>(mSize)));
#else
  if (mSize > 0) {
    --mSize;
#endif
#ifdef MOZ_FIREBLOOD_GECKO
    size_t offset = fb_xpcom_deque_wrap_idx(mOrigin, mSize, mCapacity);
#else
    size_t offset = modulus(mSize + mOrigin, mCapacity);
#endif
    result = mData[offset];
    mData[offset] = nullptr;
    if (!mSize) {
      mOrigin = 0;
    }
  }
  return result;
}

/**
 * This method gets called you want to remove and return
 * the first member in the container.
 *
 * @return  last item in container
 */
void* nsDequeBase::PopFront() {
  void* result = nullptr;
  if (mSize > 0) {
    NS_ASSERTION(mOrigin < mCapacity, "Error: Bad origin");
    result = mData[mOrigin];
    mData[mOrigin++] = nullptr;  // zero it out for debugging purposes.
    mSize--;
    // Cycle around if we pop off the end
    // and reset origin if when we pop the last element
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_deq2_should_reset_org(static_cast<uint64_t>(mCapacity),
                                       static_cast<uint64_t>(mOrigin),
                                       static_cast<uint64_t>(mSize)) != 0u) {
#else
    if (mCapacity == mOrigin || !mSize) {
#endif
      mOrigin = 0;
    }
  }
  return result;
}

/**
 * This method gets called you want to peek at the bottom
 * member without removing it.
 *
 * @return  last item in container
 */
void* nsDequeBase::Peek() const {
  void* result = nullptr;
  if (mSize > 0) {
#ifdef MOZ_FIREBLOOD_GECKO
    result = mData[fb_xpcom_deque_wrap_idx(mOrigin, mSize - 1, mCapacity)];
#else
    result = mData[modulus(mSize - 1 + mOrigin, mCapacity)];
#endif
  }
  return result;
}

/**
 * This method gets called you want to peek at the topmost
 * member without removing it.
 *
 * @return  last item in container
 */
void* nsDequeBase::PeekFront() const {
  void* result = nullptr;
  if (mSize > 0) {
    result = mData[mOrigin];
  }
  return result;
}

/**
 * Call this to retrieve the ith element from this container.
 * Keep in mind that accessing the underlying elements is
 * done in a relative fashion. Object 0 is not necessarily
 * the first element (the first element is at mOrigin).
 *
 * @param   aIndex : 0 relative offset of item you want
 * @return  void* or null
 */
void* nsDequeBase::ObjectAt(size_t aIndex) const {
  void* result = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_deq2_in_bounds(static_cast<uint64_t>(aIndex),
                              static_cast<uint64_t>(mSize)) != 0u) {
#else
  if (aIndex < mSize) {
#endif
#ifdef MOZ_FIREBLOOD_GECKO
    result = mData[fb_xpcom_deque_wrap_idx(mOrigin, aIndex, mCapacity)];
#else
    result = mData[modulus(mOrigin + aIndex, mCapacity)];
#endif
  }
  return result;
}
}  // namespace detail
}  // namespace mozilla

/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsHtml5OwningUTF16Buffer.h"

#include "mozilla/Span.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

nsHtml5OwningUTF16Buffer::nsHtml5OwningUTF16Buffer(char16_t* aBuffer)
    : nsHtml5UTF16Buffer(aBuffer, 0), next(nullptr), key(nullptr) {}

nsHtml5OwningUTF16Buffer::nsHtml5OwningUTF16Buffer(void* aKey)
    : nsHtml5UTF16Buffer(nullptr, 0), next(nullptr), key(aKey) {}

nsHtml5OwningUTF16Buffer::~nsHtml5OwningUTF16Buffer() {
  DeleteBuffer();

  // This is to avoid dtor recursion on 'next', bug 706932.
  RefPtr<nsHtml5OwningUTF16Buffer> tail;
  tail.swap(next);
#ifdef MOZ_FIREBLOOD_GECKO
  while (fb_xpcom_ob5_tail_alive(
             tail ? 1u : 0u,
             tail ? fb_xpcom_ob5_is_ref_one(static_cast<uint64_t>(tail->mRefCnt)) : 0u) != 0u) {
#else
  while (tail && tail->mRefCnt == 1) {
#endif
    RefPtr<nsHtml5OwningUTF16Buffer> tmp;
    tmp.swap(tail->next);
    tail.swap(tmp);
  }
}

// static
already_AddRefed<nsHtml5OwningUTF16Buffer>
nsHtml5OwningUTF16Buffer::FalliblyCreate(int32_t aLength) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ob5_has_length(aLength) == 0u) {
    return nullptr;
  }
#endif
  char16_t* newBuf = new (mozilla::fallible) char16_t[aLength];
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ob5_has_buf(newBuf ? 1u : 0u) == 0u) {
#else
  if (!newBuf) {
#endif
    return nullptr;
  }
  RefPtr<nsHtml5OwningUTF16Buffer> newObj =
      new (mozilla::fallible) nsHtml5OwningUTF16Buffer(newBuf);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_ob5_has_obj(newObj ? 1u : 0u) == 0u) {
#else
  if (!newObj) {
#endif
    delete[] newBuf;
    return nullptr;
  }
  return newObj.forget();
}

void nsHtml5OwningUTF16Buffer::Swap(nsHtml5OwningUTF16Buffer* aOther) {
  nsHtml5UTF16Buffer::Swap(aOther);
}

Span<char16_t> nsHtml5OwningUTF16Buffer::TailAsSpan(int32_t aBufferSize) {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_xpcom_ob5_buf_size_ok(aBufferSize, getEnd()) != 0u);
  return {getBuffer() + getEnd(),
          static_cast<size_t>(fb_xpcom_ob5_tail_len(aBufferSize, getEnd()))};
#else
  MOZ_ASSERT(aBufferSize >= getEnd());
  return {getBuffer() + getEnd(), static_cast<size_t>(aBufferSize - getEnd())};
#endif
}

void nsHtml5OwningUTF16Buffer::AdvanceEnd(int32_t aNumberOfCodeUnits) {
#ifdef MOZ_FIREBLOOD_GECKO
  setEnd(fb_xpcom_ob5_new_end(getEnd(), aNumberOfCodeUnits));
#else
  setEnd(getEnd() + aNumberOfCodeUnits);
#endif
}

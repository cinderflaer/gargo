/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsString.h"
#include "mozilla/uniffi/OwnedRustBuffer.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::uniffi {

using dom::ArrayBuffer;

OwnedRustBuffer::OwnedRustBuffer(const RustBuffer& aBuf) : mBuf(aBuf) {}

OwnedRustBuffer OwnedRustBuffer::FromArrayBuffer(
    const ArrayBuffer& aArrayBuffer) {
  return aArrayBuffer.ProcessData(
      [](const Span<uint8_t>& aData,
         JS::AutoCheckCannotGC&&) -> OwnedRustBuffer {
        uint64_t bufLen = aData.Length();

        RustCallStatus status{};
        RustBuffer buf =
            uniffi_rustbuffer_alloc(static_cast<uint64_t>(bufLen), &status);
#ifdef MOZ_FIREBLOOD_GECKO
        buf.len = fb_media_orb_copy_len(bufLen);

        MOZ_RELEASE_ASSERT(fb_media_orb_alloc_ok(status.code),
                           "uniffi_rustbuffer_alloc cannot fail in Gecko");
#else
        buf.len = bufLen;

        // uniffi_rustbuffer_alloc cannot fail within gecko as we build with
        // `panic=abort`, and allocations default to infallible.
        MOZ_RELEASE_ASSERT(status.code == 0,
                           "uniffi_rustbuffer_alloc cannot fail in Gecko");
#endif
        memcpy(buf.data, aData.Elements(), bufLen);
        return OwnedRustBuffer(buf);
      });
}

OwnedRustBuffer::OwnedRustBuffer(OwnedRustBuffer&& aOther) : mBuf(aOther.mBuf) {
  aOther.mBuf = RustBuffer{0};
}

OwnedRustBuffer& OwnedRustBuffer::operator=(OwnedRustBuffer&& aOther) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_orb_should_free_other(&aOther == this)) {
#else
  if (&aOther != this) {
#endif
    FreeData();
  }
  mBuf = aOther.mBuf;
  aOther.mBuf = RustBuffer{0};
  return *this;
}

void OwnedRustBuffer::FreeData() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_orb_should_free_data(IsValid())) {
    RustCallStatus status{};
    uniffi_rustbuffer_free(mBuf, &status);
    MOZ_RELEASE_ASSERT(fb_media_orb_free_ok(status.code),
                       "Freeing a rustbuffer should never fail");
#else
  if (IsValid()) {
    RustCallStatus status{};
    uniffi_rustbuffer_free(mBuf, &status);
    MOZ_RELEASE_ASSERT(status.code == 0,
                       "Freeing a rustbuffer should never fail");
#endif
    mBuf = {0};
  }
}

OwnedRustBuffer::~OwnedRustBuffer() { FreeData(); }

RustBuffer OwnedRustBuffer::IntoRustBuffer() {
  RustBuffer rv = mBuf;
  mBuf = {};
  return rv;
}

void OwnedRustBuffer::IntoArrayBuffer(JSContext* aCx,
                                      JS::MutableHandle<JSObject*> aResult,
                                      ErrorResult& aError) {
  auto len = mBuf.len;
  void* data = mBuf.data;
  auto userData = std::make_unique<OwnedRustBuffer>(std::move(*this));
  UniquePtr<void, JS::BufferContentsDeleter> dataPtr{
      data, {&ArrayBufferFreeFunc, userData.release()}};

  JS::Rooted<JSObject*> obj(
      aCx, JS::NewExternalArrayBuffer(aCx, len, std::move(dataPtr)));
#ifdef MOZ_FIREBLOOD_GECKO
  if (!fb_media_orb_has_obj(obj != nullptr)) {
#else
  if (!obj) {
#endif
    aError.NoteJSContextException(aCx);
    return;
  }
  aResult.set(obj);
}

void OwnedRustBuffer::ArrayBufferFreeFunc(void* contents, void* userData) {
  UniquePtr<OwnedRustBuffer> buf{reinterpret_cast<OwnedRustBuffer*>(userData)};
}
}  // namespace mozilla::uniffi

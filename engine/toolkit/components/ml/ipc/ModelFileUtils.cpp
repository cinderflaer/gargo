/* -*- Mode: C++; tab-width: 8; indent-tabs-mode: nil; c-basic-offset: 2 -*- */
/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ModelFileUtils.h"

#include "mozilla/ErrorNames.h"
#include "mozilla/ErrorResult.h"
#include "mozilla/Logging.h"
#include "mozilla/dom/BindingUtils.h"
#include "mozilla/dom/Blob.h"
#include "mozilla/dom/BlobBinding.h"
#include "mozilla/ipc/FileDescriptor.h"
#include "nsIFileStreams.h"
#include "nsIInputStream.h"
#include "prio.h"
#include "private/pprio.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::hwinference {

extern LazyLogModule gHWInferenceLog;
#define LOGE(...) MOZ_LOG_FMT(gHWInferenceLog, LogLevel::Error, __VA_ARGS__)

nsresult BlobJSObjectToFileDescriptor(JSContext* aCx,
                                      JS::Handle<JS::Value> aValue,
                                      ipc::FileDescriptor* aDesc) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_mfu_is_object_val(aValue.isObject() ? 1 : 0) == 0) {
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (!aValue.isObject()) {
    return NS_ERROR_UNEXPECTED;
  }
#endif

  RefPtr<dom::Blob> blob;
  nsresult rv = UNWRAP_OBJECT(Blob, &aValue.toObject(), blob);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_mfu_unwrap_failed(NS_FAILED(rv) ? 1 : 0) != 0) {
    LOGE("BlobJSObjectToFileDescriptor - ERROR: Failed to unwrap Blob: {}", rv);
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    LOGE("BlobJSObjectToFileDescriptor - ERROR: Failed to unwrap Blob: {}", rv);
    return rv;
  }
#endif

  ErrorResult errorResult;
  nsCOMPtr<nsIInputStream> stream;
  blob->CreateInputStream(getter_AddRefs(stream), errorResult);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_mfu_stream_failed(errorResult.Failed() ? 1 : 0) != 0) {
    LOGE(
        "BlobJSObjectToFileDescriptor - ERROR: Failed to create input stream "
        "from blob");
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (errorResult.Failed()) {
    LOGE(
        "BlobJSObjectToFileDescriptor - ERROR: Failed to create input stream "
        "from blob");
    return NS_ERROR_UNEXPECTED;
  }
#endif

  nsCOMPtr<nsIFileMetadata> fileMetadata = do_QueryInterface(stream);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_mfu_has_metadata(fileMetadata != nullptr ? 1 : 0) == 0) {
    LOGE(
        "BlobJSObjectToFileDescriptor - ERROR: Stream doesn't support "
        "nsIFileMetadata");
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (!fileMetadata) {
    LOGE(
        "BlobJSObjectToFileDescriptor - ERROR: Stream doesn't support "
        "nsIFileMetadata");
    return NS_ERROR_UNEXPECTED;
  }
#endif

  PRFileDesc* fileDesc;
  nsresult getRv = fileMetadata->GetFileDescriptor(&fileDesc);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_mfu_get_fd_failed(NS_FAILED(getRv) ? 1 : 0) != 0) {
    LOGE("BlobJSObjectToFileDescriptor - ERROR: GetFileDescriptor failed: {}",
         getRv);
    return getRv;
  }
#else
  if (NS_FAILED(getRv)) {
    LOGE("BlobJSObjectToFileDescriptor - ERROR: GetFileDescriptor failed: {}",
         getRv);
    return getRv;
  }
#endif

  ipc::FileDescriptor fd(ipc::FileDescriptor::PlatformHandleType(
      PR_FileDesc2NativeHandle(fileDesc)));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_mfu_fd_valid(fd.IsValid() ? 1 : 0) == 0) {
    LOGE("BlobJSObjectToFileDescriptor - ERROR: Failed to get native handle");
    return NS_ERROR_UNEXPECTED;
  }
#else
  if (!fd.IsValid()) {
    LOGE("BlobJSObjectToFileDescriptor - ERROR: Failed to get native handle");
    return NS_ERROR_UNEXPECTED;
  }
#endif

  *aDesc = std::move(fd);
  return NS_OK;
}

#undef LOGE

}  // namespace mozilla::hwinference

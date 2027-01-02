/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/devtools/FileDescriptorOutputStream.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif
#include "private/pprio.h"

namespace mozilla {
namespace devtools {

/* static */
already_AddRefed<FileDescriptorOutputStream> FileDescriptorOutputStream::Create(
    const ipc::FileDescriptor& fileDescriptor) {
  if (NS_WARN_IF(!fileDescriptor.IsValid())) return nullptr;

  auto rawFD = fileDescriptor.ClonePlatformHandle();
  PRFileDesc* prfd = PR_ImportFile(PROsfd(rawFD.release()));
  if (NS_WARN_IF(!prfd)) return nullptr;

  RefPtr<FileDescriptorOutputStream> stream =
      new FileDescriptorOutputStream(prfd);
  return stream.forget();
}

NS_IMPL_ISUPPORTS(FileDescriptorOutputStream, nsIOutputStream);

NS_IMETHODIMP
FileDescriptorOutputStream::Close() {
  // Repeatedly closing is idempotent.
  if (!fd) return NS_OK;

  if (PR_Close(fd) != PR_SUCCESS) return NS_ERROR_FAILURE;
  fd = nullptr;
  return NS_OK;
}

NS_IMETHODIMP
FileDescriptorOutputStream::StreamStatus() {
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_mod_fdout_status_rv(
      fd ? 1 : 0, static_cast<uint32_t>(NS_OK),
      static_cast<uint32_t>(NS_ERROR_FAILURE)));
#else
  return fd ? NS_OK : NS_ERROR_FAILURE;
#endif
}

NS_IMETHODIMP
FileDescriptorOutputStream::Write(const char* buf, uint32_t count,
                                  uint32_t* retval) {
  if (NS_WARN_IF(!fd)) return NS_ERROR_FAILURE;

  auto written = PR_Write(fd, buf, count);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_fdout_write_ok(static_cast<int64_t>(written)) == 0) {
    return NS_ERROR_FAILURE;
  }
#else
  if (written < 0) return NS_ERROR_FAILURE;
#endif
  *retval = written;
  return NS_OK;
}

NS_IMETHODIMP
FileDescriptorOutputStream::Flush() {
  if (NS_WARN_IF(!fd)) return NS_ERROR_FAILURE;

#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_mod_fdout_sync_rv(
      PR_Sync(fd) == PR_SUCCESS ? 1 : 0, static_cast<uint32_t>(NS_OK),
      static_cast<uint32_t>(NS_ERROR_FAILURE)));
#else
  return PR_Sync(fd) == PR_SUCCESS ? NS_OK : NS_ERROR_FAILURE;
#endif
}

NS_IMETHODIMP
FileDescriptorOutputStream::WriteFrom(nsIInputStream* /*fromStream*/,
                                      uint32_t /*count*/,
                                      uint32_t* /*retval*/) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
FileDescriptorOutputStream::WriteSegments(nsReadSegmentFun /*reader*/,
                                          void* /*closure*/, uint32_t /*count*/,
                                          uint32_t* /*retval*/) {
  return NS_ERROR_NOT_IMPLEMENTED;
}

NS_IMETHODIMP
FileDescriptorOutputStream::IsNonBlocking(bool* retval) {
  *retval = false;
  return NS_OK;
}

}  // namespace devtools
}  // namespace mozilla

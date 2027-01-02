/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FileDescriptor.h"

#include "mozilla/ipc/ProtocolMessageUtils.h"
#include "nsDebug.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#ifdef XP_WIN
#  include <windows.h>
#  include "ProtocolUtils.h"
#else  // XP_WIN
#  include <unistd.h>
#endif  // XP_WIN

namespace mozilla {
namespace ipc {

FileDescriptor::FileDescriptor() = default;

FileDescriptor::FileDescriptor(const FileDescriptor& aOther)
    : mHandle(DuplicateFileHandle(aOther.mHandle.get())) {}

FileDescriptor::FileDescriptor(FileDescriptor&& aOther)
    : mHandle(std::move(aOther.mHandle)) {}

FileDescriptor::FileDescriptor(PlatformHandleType aHandle)
    : mHandle(DuplicateFileHandle(aHandle)) {
  if (FileHandleIsValid(aHandle)) {
    MOZ_RELEASE_ASSERT(mHandle);
  }
}

FileDescriptor::FileDescriptor(UniquePlatformHandle&& aHandle)
    : mHandle(std::move(aHandle)) {}

FileDescriptor& FileDescriptor::operator=(const FileDescriptor& aOther) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_ipc_fd_should_assign(this == &aOther ? 1u : 0u)) {
    mHandle = aOther.ClonePlatformHandle();
  }
#else
  if (this != &aOther) {
    mHandle = aOther.ClonePlatformHandle();
  }
#endif
  return *this;
}

FileDescriptor& FileDescriptor::operator=(FileDescriptor&& aOther) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_widget_ipc_fd_should_assign(this == &aOther ? 1u : 0u)) {
    mHandle = std::move(aOther.mHandle);
  }
#else
  if (this != &aOther) {
    mHandle = std::move(aOther.mHandle);
  }
#endif
  return *this;
}

bool FileDescriptor::IsValid() const {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_widget_ipc_fd_is_valid(mHandle != nullptr ? 1u : 0u) != 0u;
#else
  return mHandle != nullptr;
#endif
}

FileDescriptor::UniquePlatformHandle FileDescriptor::ClonePlatformHandle()
    const {
  return FileDescriptor(mHandle.get()).TakePlatformHandle();
}

FileDescriptor::UniquePlatformHandle FileDescriptor::TakePlatformHandle() {
  return UniquePlatformHandle(mHandle.release());
}

bool FileDescriptor::operator==(const FileDescriptor& aOther) const {
  return mHandle == aOther.mHandle;
}

}  // namespace ipc
}  // namespace mozilla

namespace IPC {

void ParamTraits<mozilla::ipc::FileDescriptor>::Write(
    MessageWriter* aWriter, const mozilla::ipc::FileDescriptor& aParam) {
  WriteParam(aWriter, aParam.ClonePlatformHandle());
}

bool ParamTraits<mozilla::ipc::FileDescriptor>::Read(
    MessageReader* aReader, mozilla::ipc::FileDescriptor* aResult) {
  mozilla::UniqueFileHandle handle;
  if (!ReadParam(aReader, &handle)) {
    return false;
  }

  *aResult = mozilla::ipc::FileDescriptor(std::move(handle));
  return true;
}

}  // namespace IPC

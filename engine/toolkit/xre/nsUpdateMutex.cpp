/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsUpdateMutex.h"

#include "mozilla/DebugOnly.h"
#include "mozilla/StaticMutex.h"
#include "nsIFile.h"
#include "nsProfileLock.h"
#include "nsXULAppAPI.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

mozilla::StaticMutex UpdateMutexImpl::sInProcessMutex;

bool UpdateMutexImpl::TryLock() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_upmx_try_lock_ok(sInProcessMutex.TryLock() ? 1 : 0) == 0) {
    return false;
  }
#else
  if (!sInProcessMutex.TryLock()) {
    return false;
  }
#endif

  bool success = [&crossProcessLock = mCrossProcessLock]() {
    nsCOMPtr<nsIFile> updRoot;
    nsresult nsrv =
        NS_GetSpecialDirectory(XRE_UPDATE_ROOT_DIR, getter_AddRefs(updRoot));
    if (NS_FAILED(nsrv)) {
      return false;
    }

    nsrv = updRoot->Create(nsIFile::DIRECTORY_TYPE, 0755);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_upmx_create_dir_failed(
            NS_FAILED(nsrv) ? 1 : 0,
            nsrv == NS_ERROR_FILE_ALREADY_EXISTS ? 1 : 0) != 0) {
      return false;
    }
#else
    if (NS_FAILED(nsrv) && nsrv != NS_ERROR_FILE_ALREADY_EXISTS) {
      return false;
    }
#endif

    return NS_SUCCEEDED(crossProcessLock.Lock(updRoot, nullptr));
  }();

  if (!success) {
    sInProcessMutex.Unlock();
  }

  return success;
}

void UpdateMutexImpl::Unlock() {
  sInProcessMutex.AssertCurrentThreadOwns();

  mozilla::DebugOnly<nsresult> nsrv = mCrossProcessLock.Unlock();
#ifdef DEBUG
  if (!NS_SUCCEEDED(nsrv)) {
    MOZ_CRASH_UNSAFE_PRINTF(
        "failed to unlock the update mutex's nsProfileLock -- got 0x%08x",
        static_cast<uint32_t>(nsrv.inspect()));
  }
#endif

  sInProcessMutex.Unlock();
}

NS_IMPL_ISUPPORTS(nsUpdateMutex, nsIUpdateMutex)

NS_IMETHODIMP nsUpdateMutex::IsLocked(bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_upmx_has_result_ptr(aResult != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#endif
  *aResult = mIsLocked;
  return NS_OK;
}

NS_IMETHODIMP nsUpdateMutex::TryLock(bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_upmx_has_result_ptr(aResult != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
  if (fb_media_upmx_should_acquire(mIsLocked ? 1 : 0) != 0) {
    mIsLocked = mUpdateMutexImpl.TryLock();
  }
#else
  if (!mIsLocked) {
    mIsLocked = mUpdateMutexImpl.TryLock();
  }
#endif
  *aResult = mIsLocked;
  return NS_OK;
}

NS_IMETHODIMP nsUpdateMutex::Unlock() MOZ_NO_THREAD_SAFETY_ANALYSIS {
  // Thread safety analysis cannot make sense out of a conditional release
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_upmx_should_unlock(mIsLocked ? 1 : 0) != 0) {
    mUpdateMutexImpl.Unlock();
    mIsLocked = false;
  }
#else
  if (mIsLocked) {
    mUpdateMutexImpl.Unlock();
    mIsLocked = false;
  }
#endif
  return NS_OK;
}

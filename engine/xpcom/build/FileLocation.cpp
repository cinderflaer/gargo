/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FileLocation.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "nsURLHelper.h"
#include "nsZipArchive.h"

namespace mozilla {

FileLocation::FileLocation() = default;

FileLocation::~FileLocation() = default;

FileLocation::FileLocation(nsIFile* aFile) { Init(aFile); }

FileLocation::FileLocation(nsIFile* aFile, const nsACString& aPath) {
  Init(aFile, aPath);
}

FileLocation::FileLocation(nsZipArchive* aZip, const nsACString& aPath) {
  Init(aZip, aPath);
}

FileLocation::FileLocation(const FileLocation& aOther)

    = default;

FileLocation::FileLocation(FileLocation&& aOther)
    : mBaseFile(std::move(aOther.mBaseFile)),
      mBaseZip(std::move(aOther.mBaseZip)),
      mPath(std::move(aOther.mPath)) {
  aOther.mPath.Truncate();
}

FileLocation::FileLocation(const FileLocation& aFile, const nsACString& aPath) {
  if (aFile.IsZip()) {
    if (aFile.mBaseFile) {
      Init(aFile.mBaseFile, aFile.mPath);
    } else {
      Init(aFile.mBaseZip, aFile.mPath);
    }
    if (aPath.Length()) {
#ifdef MOZ_FIREBLOOD_GECKO
      uint64_t truncLen = fb_mod_fileloc_trunc_len(
          reinterpret_cast<const uint8_t*>(mPath.BeginReading()),
          static_cast<uint64_t>(mPath.Length()));
      mPath.Truncate(static_cast<uint32_t>(truncLen));
#else
      int32_t i = mPath.RFindChar('/');
      if (kNotFound == i) {
        mPath.Truncate(0);
      } else {
        mPath.Truncate(i + 1);
      }
#endif
      mPath += aPath;
    }
  } else {
    if (aPath.Length()) {
      nsCOMPtr<nsIFile> cfile;
      aFile.mBaseFile->GetParent(getter_AddRefs(cfile));

#if defined(XP_WIN)
      nsAutoCString pathStr(aPath);
      char* p;
      uint32_t len = pathStr.GetMutableData(&p);
      for (; len; ++p, --len) {
        if ('/' == *p) {
          *p = '\\';
        }
      }
      cfile->AppendRelativeNativePath(pathStr);
#else
      cfile->AppendRelativeNativePath(aPath);
#endif
      Init(cfile);
    } else {
      Init(aFile.mBaseFile);
    }
  }
}

void FileLocation::Init(nsIFile* aFile) {
  mBaseZip = nullptr;
  mBaseFile = aFile;
  mPath.Truncate();
}

void FileLocation::Init(nsIFile* aFile, const nsACString& aPath) {
  mBaseZip = nullptr;
  mBaseFile = aFile;
  mPath = aPath;
}

void FileLocation::Init(nsZipArchive* aZip, const nsACString& aPath) {
  mBaseZip = aZip;
  mBaseFile = nullptr;
  mPath = aPath;
}

void FileLocation::GetURIString(nsACString& aResult) const {
  if (mBaseFile) {
    net_GetURLSpecFromActualFile(mBaseFile, aResult);
  } else if (mBaseZip) {
    RefPtr<nsZipHandle> handler = mBaseZip->GetFD();
    handler->mFile.GetURIString(aResult);
  }
  if (IsZip()) {
    aResult.InsertLiteral("jar:", 0);
    aResult += "!/";
    aResult += mPath;
  }
}

already_AddRefed<nsIFile> FileLocation::GetBaseFile() {
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_floc_is_zip_with_base(IsZip() ? (mBaseZip ? 2 : 1) : 0) != 0) {
  #else
  if (IsZip() && mBaseZip) {
  #endif
    RefPtr<nsZipHandle> handler = mBaseZip->GetFD();
    if (handler) {
      return handler->mFile.GetBaseFile();
    }
    return nullptr;
  }

  nsCOMPtr<nsIFile> file = mBaseFile;
  return file.forget();
}

bool FileLocation::Equals(const FileLocation& aFile) const {
  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_floc_path_mismatch(mPath != aFile.mPath ? 1 : 0) != 0) {
  #else
  if (mPath != aFile.mPath) {
  #endif
    return false;
  }

  #ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_floc_both_base_files(mBaseFile ? 1 : 0, aFile.mBaseFile ? 1 : 0) != 0) {
  #else
  if (mBaseFile && aFile.mBaseFile) {
  #endif
    bool eq;
    return NS_SUCCEEDED(mBaseFile->Equals(aFile.mBaseFile, &eq)) && eq;
  }

  const FileLocation* a = this;
  const FileLocation* b = &aFile;
  if (a->mBaseZip) {
    RefPtr<nsZipHandle> handler = a->mBaseZip->GetFD();
    a = &handler->mFile;
  }
  if (b->mBaseZip) {
    RefPtr<nsZipHandle> handler = b->mBaseZip->GetFD();
    b = &handler->mFile;
  }

  return a->Equals(*b);
}

nsresult FileLocation::GetData(Data& aData) {
  if (!IsZip()) {
    return mBaseFile->OpenNSPRFileDesc(PR_RDONLY, 0444,
                                       getter_Transfers(aData.mFd));
  }
  aData.mZip = mBaseZip;
  if (!aData.mZip) {
    // this can return nullptr
    aData.mZip = nsZipArchive::OpenArchive(mBaseFile);
  }
  if (aData.mZip) {
    aData.mItem = aData.mZip->GetItem(mPath);
    if (aData.mItem) {
      return NS_OK;
    }
  }
  return NS_ERROR_FILE_UNRECOGNIZED_PATH;
}

nsresult FileLocation::Data::GetSize(uint32_t* aResult) {
  if (mFd) {
    PRFileInfo64 fileInfo;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_floc2_info_failed(static_cast<int32_t>(PR_GetOpenFileInfo64(mFd.get(), &fileInfo)), static_cast<int32_t>(PR_SUCCESS)) != 0) {
#else
    if (PR_SUCCESS != PR_GetOpenFileInfo64(mFd.get(), &fileInfo)) {
#endif
      return NS_ErrorAccordingToNSPR();
    }

#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_floc2_size_gt_u32(static_cast<int64_t>(fileInfo.size), static_cast<int64_t>(UINT32_MAX)) != 0) {
#else
    if (fileInfo.size > int64_t(UINT32_MAX)) {
#endif
      return NS_ERROR_FILE_TOO_BIG;
    }

    *aResult = fileInfo.size;
    return NS_OK;
  }
  if (mItem) {
    *aResult = mItem->RealSize();
    return NS_OK;
  }
  return NS_ERROR_NOT_INITIALIZED;
}

nsresult FileLocation::Data::Copy(char* aBuf, uint32_t aLen) {
  if (mFd) {
    for (uint32_t totalRead = 0; totalRead < aLen;) {
      int32_t read = PR_Read(mFd.get(), aBuf + totalRead,
                             XPCOM_MIN(aLen - totalRead, uint32_t(INT32_MAX)));
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_floc2_read_neg(read) != 0) {
#else
      if (read < 0) {
#endif
        return NS_ErrorAccordingToNSPR();
      }
      totalRead += read;
    }
    return NS_OK;
  }
  if (mItem) {
    nsZipCursor cursor(mItem, mZip, reinterpret_cast<uint8_t*>(aBuf), aLen,
                       true);
    uint32_t readLen;
    cursor.Copy(&readLen);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_floc2_read_short(static_cast<uint64_t>(readLen), static_cast<uint64_t>(aLen)) != 0) {
#else
    if (readLen != aLen) {
#endif
      return NS_ERROR_FILE_CORRUPTED;
    }
    return NS_OK;
  }
  return NS_ERROR_NOT_INITIALIZED;
}

} /* namespace mozilla */

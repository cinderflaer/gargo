/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/*
 * This module implements a simple archive extractor for the PKZIP format.
 */

#define READTYPE int32_t
#include "zlib.h"
#include "nsISupportsUtils.h"
#include "mozilla/MmapFaultHandler.h"
#include "prio.h"
#include "mozilla/Attributes.h"
#include "mozilla/CheckedInt.h"
#include "mozilla/Logging.h"
#include "mozilla/MemUtils.h"
#include "mozilla/UniquePtrExtensions.h"
#include "mozilla/StaticMutex.h"
#include "mozilla/StaticPrefs_network.h"
#include "stdlib.h"
#include "nsDirectoryService.h"
#include "nsWildCard.h"
#include "nsXULAppAPI.h"
#include "nsZipArchive.h"
#include "nsString.h"
#include "prenv.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include <cinttypes>
#  include "fireblood_gecko/fireblood_gecko.h"
#endif
#if defined(XP_WIN)
#  include <windows.h>
#endif

#include <algorithm>

// For placement new used for arena allocations of zip file list
#include <new>
#define ZIP_ARENABLOCKSIZE (1 * 1024)

#ifdef XP_UNIX
#  include <sys/mman.h>
#  include <sys/types.h>
#  include <sys/stat.h>
#  include <limits.h>
#  include <unistd.h>
#elif defined(XP_WIN)
#  include <io.h>
#endif

#ifdef __SYMBIAN32__
#  include <sys/syslimits.h>
#endif /*__SYMBIAN32__*/

#ifndef XP_UNIX /* we need some constants defined in limits.h and unistd.h */
#  ifndef S_IFMT
#    define S_IFMT 0170000
#  endif
#  ifndef S_IFLNK
#    define S_IFLNK 0120000
#  endif
#  ifndef PATH_MAX
#    define PATH_MAX 1024
#  endif
#endif /* XP_UNIX */

#ifdef XP_WIN
#  include "private/pprio.h"  // To get PR_ImportFile
#endif

using namespace mozilla;

static LazyLogModule gZipLog("nsZipArchive");

#ifdef LOG
#  undef LOG
#endif
#ifdef LOG_ENABLED
#  undef LOG_ENABLED
#endif

#define LOG(args) MOZ_LOG(gZipLog, mozilla::LogLevel::Debug, args)
#define LOG_ENABLED() MOZ_LOG_TEST(gZipLog, mozilla::LogLevel::Debug)

static const uint32_t kMaxNameLength = PATH_MAX; /* Maximum name length */
// For synthetic zip entries. Date/time corresponds to 1980-01-01 00:00.
static const uint16_t kSyntheticTime = 0;
static const uint16_t kSyntheticDate = (1 + (1 << 5) + (0 << 9));

static uint16_t xtoint(const uint8_t* ii);
static uint32_t xtolong(const uint8_t* ll);
static uint32_t HashName(const char* aName, uint16_t nameLen);

class ZipArchiveLogger {
 public:
  void Init(const char* env) {
    StaticMutexAutoLock lock(sLock);

    // AddRef
    MOZ_ASSERT(mRefCnt >= 0);
    ++mRefCnt;

    if (!mFd) {
      nsCOMPtr<nsIFile> logFile;
      nsresult rv =
          NS_NewLocalFile(NS_ConvertUTF8toUTF16(env), getter_AddRefs(logFile));
      if (NS_FAILED(rv)) return;

      // Create the log file and its parent directory (in case it doesn't exist)
      rv = logFile->Create(nsIFile::NORMAL_FILE_TYPE, 0644);
      if (NS_FAILED(rv)) return;

      PRFileDesc* file;
#ifdef XP_WIN
      // PR_APPEND is racy on Windows, so open a handle ourselves with flags
      // that will work, and use PR_ImportFile to make it a PRFileDesc. This can
      // go away when bug 840435 is fixed.
      nsAutoString path;
      logFile->GetPath(path);
      if (path.IsEmpty()) return;
      HANDLE handle =
          CreateFileW(path.get(), FILE_APPEND_DATA, FILE_SHARE_WRITE, nullptr,
                      OPEN_ALWAYS, 0, nullptr);
      if (handle == INVALID_HANDLE_VALUE) return;
      file = PR_ImportFile((PROsfd)handle);
      if (!file) return;
#else
      rv = logFile->OpenNSPRFileDesc(
          PR_WRONLY | PR_CREATE_FILE | PR_APPEND | PR_SYNC, 0644, &file);
      if (NS_FAILED(rv)) return;
#endif
      mFd = file;
    }
  }

  void Write(const nsACString& zip, const char* entry) {
    StaticMutexAutoLock lock(sLock);

    if (mFd) {
      nsCString buf(zip);
      buf.Append(' ');
      buf.Append(entry);
      buf.Append('\n');
      PR_Write(mFd, buf.get(), buf.Length());
    }
  }

  void Release() {
    StaticMutexAutoLock lock(sLock);

    MOZ_ASSERT(mRefCnt > 0);
    #ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_za5_last_ref_and_fd((0 == --mRefCnt) ? (mFd ? 2 : 1) : 0) != 0) {
    #else
    if ((0 == --mRefCnt) && mFd) {
    #endif
      PR_Close(mFd);
      mFd = nullptr;
    }
  }

 private:
  static StaticMutex sLock;
  int mRefCnt MOZ_GUARDED_BY(sLock);
  PRFileDesc* mFd MOZ_GUARDED_BY(sLock);
};

StaticMutex ZipArchiveLogger::sLock;
static ZipArchiveLogger zipLog;

//***********************************************************
// For every inflation the following allocations are done:
// malloc(1 * 9520)
// malloc(32768 * 1)
//***********************************************************

nsresult gZlibInit(z_stream* zs) {
  memset(zs, 0, sizeof(z_stream));
  int zerr = inflateInit2(zs, -MAX_WBITS);
  if (zerr != Z_OK) return NS_ERROR_OUT_OF_MEMORY;

  return NS_OK;
}

nsZipHandle::nsZipHandle()
    : mFileData(nullptr),
      mLen(0),
      mMap(nullptr),
      mRefCnt(0),
      mFileStart(nullptr),
      mTotalLen(0) {}

NS_IMPL_ADDREF(nsZipHandle)
NS_IMPL_RELEASE(nsZipHandle)

nsresult nsZipHandle::Init(nsIFile* file, nsZipHandle** ret, PRFileDesc** aFd) {
  mozilla::AutoFDClose fd;
  int32_t flags = PR_RDONLY;
#if defined(XP_WIN)
  flags |= nsIFile::OS_READAHEAD;
#endif
  LOG(("ZipHandle::Init %s", file->HumanReadablePath().get()));
  nsresult rv = file->OpenNSPRFileDesc(flags, 0000, getter_Transfers(fd));
  if (NS_FAILED(rv)) return rv;

  int64_t size = PR_Available64(fd.get());
  if (size >= INT32_MAX) return NS_ERROR_FILE_TOO_BIG;

  PRFileMap* map = PR_CreateFileMap(fd.get(), size, PR_PROT_READONLY);
  if (!map) return NS_ERROR_FAILURE;

  uint8_t* buf = (uint8_t*)PR_MemMap(map, 0, (uint32_t)size);
  // Bug 525755: PR_MemMap fails when fd points at something other than a normal
  // file.
  if (!buf) {
    PR_CloseFileMap(map);
    return NS_ERROR_FAILURE;
  }

  RefPtr<nsZipHandle> handle = new nsZipHandle();
  if (!handle) {
    PR_MemUnmap(buf, (uint32_t)size);
    PR_CloseFileMap(map);
    return NS_ERROR_OUT_OF_MEMORY;
  }

#if defined(XP_UNIX)
  // Prefetch the archive into the page cache ahead of the ZIP directory scan
  // and entry reads at startup.
  madvise(buf, (size_t)size, MADV_WILLNEED);
#  if defined(XP_LINUX)
  // Exclude large archive mappings from core dumps; the file is on disk.
  madvise(buf, (size_t)size, MADV_DONTDUMP);
#  endif
#endif

#if defined(XP_WIN)
  if (aFd) {
    *aFd = fd.release();
  }
#else
  handle->mNSPRFileDesc = std::move(fd);
#endif
  handle->mFile.Init(file);
  handle->mTotalLen = (uint32_t)size;
  handle->mFileStart = buf;
  rv = handle->findDataStart();
  if (NS_FAILED(rv)) {
    PR_MemUnmap(buf, (uint32_t)size);
    handle->mFileStart = nullptr;
    PR_CloseFileMap(map);
    return rv;
  }
  handle->mMap = map;
  handle.forget(ret);
  return NS_OK;
}

nsresult nsZipHandle::Init(nsZipArchive* zip, const nsACString& entry,
                           nsZipHandle** ret) {
  RefPtr<nsZipHandle> handle = new nsZipHandle();
  if (!handle) return NS_ERROR_OUT_OF_MEMORY;

  LOG(("ZipHandle::Init entry %s", PromiseFlatCString(entry).get()));

  nsZipItem* item = zip->GetItem(entry);
  if (item && item->Compression() == DEFLATED &&
      StaticPrefs::network_jar_max_entry_size()) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_zipa3_exceeds_max_entry(
            static_cast<uint64_t>(item->RealSize()),
            static_cast<uint64_t>(StaticPrefs::network_jar_max_entry_size())) != 0) {
#else
    if (item->RealSize() > StaticPrefs::network_jar_max_entry_size()) {
#endif
      return NS_ERROR_OUT_OF_MEMORY;
    }
  }

  handle->mBuf = std::make_unique<nsZipItemPtr<uint8_t>>(zip, entry);
  if (!handle->mBuf) return NS_ERROR_OUT_OF_MEMORY;

  if (!handle->mBuf->Buffer()) return NS_ERROR_UNEXPECTED;

  handle->mMap = nullptr;
  handle->mFile.Init(zip, entry);
  handle->mTotalLen = handle->mBuf->Length();
  handle->mFileStart = handle->mBuf->Buffer();
  nsresult rv = handle->findDataStart();
  if (NS_FAILED(rv)) {
    return rv;
  }
  handle.forget(ret);
  return NS_OK;
}

nsresult nsZipHandle::Init(const uint8_t* aData, uint32_t aLen,
                           nsZipHandle** aRet) {
  RefPtr<nsZipHandle> handle = new nsZipHandle();

  handle->mFileStart = aData;
  handle->mTotalLen = aLen;
  nsresult rv = handle->findDataStart();
  if (NS_FAILED(rv)) {
    return rv;
  }
  handle.forget(aRet);
  return NS_OK;
}

// This function finds the start of the ZIP data. If the file is a regular ZIP,
// this is just the start of the file. If the file is a CRX file, the start of
// the data is after the CRX header.
//
// CRX header reference, version 2:
//    Header requires little-endian byte ordering with 4-byte alignment.
//    32 bits       : magicNumber   - Defined as a |char m[] = "Cr24"|.
//                                    Equivilant to |uint32_t m = 0x34327243|.
//    32 bits       : version       - Unsigned integer representing the CRX file
//                                    format version. Currently equal to 2.
//    32 bits       : pubKeyLength  - Unsigned integer representing the length
//                                    of the public key in bytes.
//    32 bits       : sigLength     - Unsigned integer representing the length
//                                    of the signature in bytes.
//    pubKeyLength  : publicKey     - Contents of the author's public key.
//    sigLength     : signature     - Signature of the ZIP content.
//                                    Signature is created using the RSA
//                                    algorithm with the SHA-1 hash function.
//
// CRX header reference, version 3:
//    Header requires little-endian byte ordering with 4-byte alignment.
//    32 bits       : magicNumber   - Defined as a |char m[] = "Cr24"|.
//                                    Equivilant to |uint32_t m = 0x34327243|.
//    32 bits       : version       - Unsigned integer representing the CRX file
//                                    format version. Currently equal to 3.
//    32 bits       : headerLength  - Unsigned integer representing the length
//                                    of the CRX header in bytes.
//    headerLength  : header        - CRXv3 header.
nsresult nsZipHandle::findDataStart() {
  // In the CRX header, integers are 32 bits. Our pointer to the file is of
  // type |uint8_t|, which is guaranteed to be 8 bits.
  const uint32_t CRXIntSize = 4;

  MMAP_FAULT_HANDLER_BEGIN_HANDLE(this)
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t fb_crx_off = 0;
  int32_t fb_crx_rc = fb_mod_crx_data_offset(
      mFileStart, static_cast<uint64_t>(mTotalLen), kCRXMagic, &fb_crx_off);
  if (fb_crx_rc < 0) {
    return NS_ERROR_FILE_CORRUPTED;
  }
  if (fb_crx_rc > 0) {
    mLen = mTotalLen - fb_crx_off;
    mFileData = mFileStart + fb_crx_off;
    return NS_OK;
  }
#else
  if (mTotalLen > CRXIntSize * 4 && xtolong(mFileStart) == kCRXMagic) {
    const uint8_t* headerData = mFileStart;
    headerData += CRXIntSize;  // Skip magic number
    uint32_t version = xtolong(headerData);
    headerData += CRXIntSize;  // Skip version
    mozilla::CheckedInt<uint32_t> checkedHeaderSize = CRXIntSize * 2;
    if (version == 3) {
      uint32_t subHeaderSize = xtolong(headerData);
      checkedHeaderSize += CRXIntSize;
      checkedHeaderSize += subHeaderSize;
    } else if (version < 3) {
      uint32_t pubKeyLength = xtolong(headerData);
      headerData += CRXIntSize;
      uint32_t sigLength = xtolong(headerData);
      checkedHeaderSize += CRXIntSize * 2;
      checkedHeaderSize += pubKeyLength;
      checkedHeaderSize += sigLength;
    } else {
      return NS_ERROR_FILE_CORRUPTED;
    }
    if (!checkedHeaderSize.isValid()) {
      return NS_ERROR_FILE_CORRUPTED;
    }
    uint32_t headerSize = checkedHeaderSize.value();
    if (mTotalLen > headerSize) {
      mLen = mTotalLen - headerSize;
      mFileData = mFileStart + headerSize;
      return NS_OK;
    }
    return NS_ERROR_FILE_CORRUPTED;
  }
#endif
  mLen = mTotalLen;
  mFileData = mFileStart;
  MMAP_FAULT_HANDLER_CATCH(NS_ERROR_FAILURE)
  return NS_OK;
}

int64_t nsZipHandle::SizeOfMapping() { return mTotalLen; }

nsresult nsZipHandle::GetNSPRFileDesc(PRFileDesc** aNSPRFileDesc) {
  if (!aNSPRFileDesc) {
    return NS_ERROR_ILLEGAL_VALUE;
  }

  *aNSPRFileDesc = mNSPRFileDesc.get();
  if (!mNSPRFileDesc) {
    return NS_ERROR_NOT_AVAILABLE;
  }

  return NS_OK;
}

nsZipHandle::~nsZipHandle() {
  if (mMap) {
    PR_MemUnmap((void*)mFileStart, mTotalLen);
    PR_CloseFileMap(mMap);
  }
  mFileStart = nullptr;
  mFileData = nullptr;
  mMap = nullptr;
  mBuf = nullptr;
}

//***********************************************************
//      nsZipArchive  --  public methods
//***********************************************************

//---------------------------------------------
//  nsZipArchive::OpenArchive
//---------------------------------------------
/* static */
already_AddRefed<nsZipArchive> nsZipArchive::OpenArchive(
    nsZipHandle* aZipHandle, PRFileDesc* aFd, bool aAllowOptimizedLayout) {
  nsresult rv;
  RefPtr<nsZipArchive> self(
      new nsZipArchive(aZipHandle, aFd, aAllowOptimizedLayout, rv));
  LOG(("ZipHandle::OpenArchive[%p]", self.get()));
  if (NS_FAILED(rv)) {
    self = nullptr;
  }
  return self.forget();
}

/* static */
already_AddRefed<nsZipArchive> nsZipArchive::OpenArchive(
    nsIFile* aFile, bool aAllowOptimizedLayout) {
  RefPtr<nsZipHandle> handle;
#if defined(XP_WIN)
  mozilla::AutoFDClose fd;
  nsresult rv =
      nsZipHandle::Init(aFile, getter_AddRefs(handle), getter_Transfers(fd));
#else
  nsresult rv = nsZipHandle::Init(aFile, getter_AddRefs(handle));
#endif
  if (NS_FAILED(rv)) return nullptr;

#if defined(XP_WIN)
  return OpenArchive(handle, fd.get(), aAllowOptimizedLayout);
#else
  return OpenArchive(handle, nullptr, aAllowOptimizedLayout);
#endif
}

//---------------------------------------------
//  nsZipArchive::Test
//---------------------------------------------
nsresult nsZipArchive::Test(const nsACString& aEntryName) {
  nsZipItem* currItem;

  if (aEntryName.Length())  // only test specified item
  {
    currItem = GetItem(aEntryName);
    if (!currItem) return NS_ERROR_FILE_NOT_FOUND;
    //-- don't test (synthetic) directory items
    if (currItem->IsDirectory()) return NS_OK;
    return ExtractFile(currItem, nullptr, nullptr);
  }

  // test all items in archive
  for (auto* item : mFiles) {
    for (currItem = item; currItem; currItem = currItem->next) {
      //-- don't test (synthetic) directory items
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_za2_is_dir(currItem->IsDirectory() ? 1 : 0) != 0) continue;
      nsresult rv = ExtractFile(currItem, nullptr, nullptr);
      if (fb_mod_za2_rv_not_ok(static_cast<uint32_t>(rv),
                               static_cast<uint32_t>(NS_OK)) != 0)
        return rv;
#else
      if (currItem->IsDirectory()) continue;
      nsresult rv = ExtractFile(currItem, nullptr, nullptr);
      if (rv != NS_OK) return rv;
#endif
    }
  }

  return NS_OK;
}

//---------------------------------------------
// nsZipArchive::GetItem
//---------------------------------------------
nsZipItem* nsZipArchive::GetItem(const nsACString& aEntryName) {
  MutexAutoLock lock(mLock);

  LOG(("ZipHandle::GetItem[%p] %s", this,
       PromiseFlatCString(aEntryName).get()));
  if (aEntryName.Length()) {
    uint32_t len = aEntryName.Length();
    //-- If the request is for a directory, make sure that synthetic entries
    //-- are created for the directories without their own entry.
    if (!mBuiltSynthetics) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_zip_is_dir_entry_name(
              reinterpret_cast<const uint8_t*>(aEntryName.BeginReading()),
              static_cast<uint64_t>(len)) != 0) {
#else
      if ((len > 0) && (aEntryName[len - 1] == '/')) {
#endif
        if (BuildSynthetics() != NS_OK) return nullptr;
      }
    }
    MMAP_FAULT_HANDLER_BEGIN_HANDLE(mFd)
    nsZipItem* item = mFiles[HashName(aEntryName.BeginReading(), len)];
    while (item) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_zip_entry_eq(
              reinterpret_cast<const uint8_t*>(aEntryName.BeginReading()),
              static_cast<uint64_t>(len),
              reinterpret_cast<const uint8_t*>(item->Name()),
              static_cast<uint64_t>(item->nameLength)) != 0) {
#else
      if ((len == item->nameLength) &&
          (!memcmp(aEntryName.BeginReading(), item->Name(), len))) {
#endif
        // Successful GetItem() is a good indicator that the file is about to be
        // read
        #ifdef MOZ_FIREBLOOD_GECKO
        if (fb_mod_za5_log_and_uri(mUseZipLog ? 1 : 0, static_cast<uint64_t>(mURI.Length())) != 0) {
        #else
        if (mUseZipLog && mURI.Length()) {
        #endif
          zipLog.Write(mURI, PromiseFlatCString(aEntryName).get());
        }
        return item;  //-- found it
      }
      item = item->next;
    }
    MMAP_FAULT_HANDLER_CATCH(nullptr)
  }
  return nullptr;
}

//---------------------------------------------
// nsZipArchive::ExtractFile
// This extracts the item to the filehandle provided.
// If 'aFd' is null, it only tests the extraction.
// On extraction error(s) it removes the file.
//---------------------------------------------
nsresult nsZipArchive::ExtractFile(nsZipItem* item, nsIFile* outFile,
                                   PRFileDesc* aFd) {
  MutexAutoLock lock(mLock);
  LOG(("ZipHandle::ExtractFile[%p]", this));
  if (!item) return NS_ERROR_ILLEGAL_VALUE;
  if (!mFd) return NS_ERROR_FAILURE;

  // Directory extraction is handled in nsJAR::Extract,
  // so the item to be extracted should never be a directory
  MOZ_ASSERT(!item->IsDirectory());

  Bytef outbuf[ZIP_BUFLEN];

  nsZipCursor cursor(item, this, outbuf, ZIP_BUFLEN, true);

  nsresult rv = NS_OK;

  while (true) {
    uint32_t count = 0;
    uint8_t* buf = cursor.Read(&count);
    if (!buf) {
      rv = NS_ERROR_FILE_CORRUPTED;
      break;
    }
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_za2_count_zero(static_cast<uint32_t>(count)) != 0) {
      break;
    }

    if (aFd && fb_mod_za2_short_write(
                   static_cast<int32_t>(PR_Write(aFd, buf, count)),
                   static_cast<int32_t>(count)) != 0) {
#else
    if (count == 0) {
      break;
    }

    if (aFd && PR_Write(aFd, buf, count) < (READTYPE)count) {
#endif
      rv = NS_ERROR_FILE_NO_DEVICE_SPACE;
      break;
    }
  }

  //-- delete the file on errors
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za2_has_fd(aFd ? 1 : 0) != 0) {
    PR_Close(aFd);
    if (fb_mod_za2_should_remove(NS_FAILED(rv) ? 1 : 0, outFile ? 1 : 0) != 0) {
#else
  if (aFd) {
    PR_Close(aFd);
    if (NS_FAILED(rv) && outFile) {
#endif
      outFile->Remove(false);
    }
  }

  return rv;
}

//---------------------------------------------
// nsZipArchive::FindInit
//---------------------------------------------
nsresult nsZipArchive::FindInit(const char* aPattern, nsZipFind** aFind) {
  if (!aFind) return NS_ERROR_ILLEGAL_VALUE;

  MutexAutoLock lock(mLock);

  LOG(("ZipHandle::FindInit[%p]", this));
  // null out param in case an error happens
  *aFind = nullptr;

  bool regExp = false;
  char* pattern = nullptr;

  // Create synthetic directory entries on demand
  nsresult rv = BuildSynthetics();
  if (rv != NS_OK) return rv;

  // validate the pattern
  if (aPattern) {
    switch (NS_WildCardValid((char*)aPattern)) {
      case INVALID_SXP:
        return NS_ERROR_ILLEGAL_VALUE;

      case NON_SXP:
        regExp = false;
        break;

      case VALID_SXP:
        regExp = true;
        break;

      default:
        // undocumented return value from RegExpValid!
        MOZ_ASSERT(false);
        return NS_ERROR_ILLEGAL_VALUE;
    }

    pattern = strdup(aPattern);
    if (!pattern) return NS_ERROR_OUT_OF_MEMORY;
  }

  *aFind = new nsZipFind(this, pattern, regExp);
  if (!*aFind) {
    free(pattern);
    return NS_ERROR_OUT_OF_MEMORY;
  }

  return NS_OK;
}

//---------------------------------------------
// nsZipFind::FindNext
//---------------------------------------------
nsresult nsZipFind::FindNext(const char** aResult, uint16_t* aNameLen) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za2_bad_out_ptrs(aResult ? 1 : 0, aNameLen ? 1 : 0) != 0)
    return NS_ERROR_ILLEGAL_VALUE;
#else
  if (!aResult || !aNameLen) return NS_ERROR_ILLEGAL_VALUE;
#endif
  NS_ENSURE_TRUE(mArchive, NS_ERROR_FILE_NOT_FOUND);

  MutexAutoLock lock(mArchive->mLock);
  *aResult = nullptr;
  *aNameLen = 0;
  MMAP_FAULT_HANDLER_BEGIN_HANDLE(mArchive->GetFD())
  // we start from last match, look for next
  while (mSlot < ZIP_TABSIZE) {
    // move to next in current chain, or move to new slot
    mItem = mItem ? mItem->next : mArchive->mFiles[mSlot];

    bool found = false;
    if (!mItem)
      ++mSlot;  // no more in this chain, move to next slot
    else if (!mPattern)
      found = true;  // always match
    else if (mRegExp) {
      char buf[kMaxNameLength + 1];
      memcpy(buf, mItem->Name(), mItem->nameLength);
      buf[mItem->nameLength] = '\0';
      found = (NS_WildCardMatch(buf, mPattern, false) == MATCH);
    } else
#ifdef MOZ_FIREBLOOD_GECKO
      found = fb_mod_zip_entry_eq(
                  reinterpret_cast<const uint8_t*>(mItem->Name()),
                  static_cast<uint64_t>(mItem->nameLength),
                  reinterpret_cast<const uint8_t*>(mPattern),
                  static_cast<uint64_t>(::strlen(mPattern))) != 0;
#else
      found = ((mItem->nameLength == strlen(mPattern)) &&
               (memcmp(mItem->Name(), mPattern, mItem->nameLength) == 0));
#endif
    if (found) {
      // Need also to return the name length, as it is NOT zero-terminatdd...
      *aResult = mItem->Name();
      *aNameLen = mItem->nameLength;
      LOG(("ZipHandle::FindNext[%p] %s", this, *aResult));
      return NS_OK;
    }
  }
  MMAP_FAULT_HANDLER_CATCH(NS_ERROR_FAILURE)
  LOG(("ZipHandle::FindNext[%p] not found %s", this, mPattern));
  // Release the archive.
  mArchive = nullptr;
  mItem = nullptr;
  return NS_ERROR_FILE_NOT_FOUND;
}

//***********************************************************
//      nsZipArchive  --  private implementation
//***********************************************************

//---------------------------------------------
//  nsZipArchive::CreateZipItem
//---------------------------------------------
nsZipItem* nsZipArchive::CreateZipItem() {
  // Arena allocate the nsZipItem
  return (nsZipItem*)mArena.Allocate(sizeof(nsZipItem), mozilla::fallible);
}

//---------------------------------------------
//  nsZipArchive::BuildFileList
//---------------------------------------------
nsresult nsZipArchive::BuildFileList(
    PRFileDesc* aFd, bool aAllowOptimizedLayout) MOZ_NO_THREAD_SAFETY_ANALYSIS {
  // We're only called from the constructor, but need to call
  // CreateZipItem(), which touches locked data, and modify mFiles.  Turn
  // off thread-safety, which normally doesn't apply for constructors
  // anyways

  // Get archive size using end pos
  const uint8_t* buf;
  const uint8_t* startp = mFd->mFileData;
  const uint8_t* endp = startp + mFd->mLen;
  MMAP_FAULT_HANDLER_BEGIN_HANDLE(mFd)
  uint32_t centralOffset = 4;
  LOG(("ZipHandle::BuildFileList[%p]", this));
  // Only perform readahead in the parent process. Children processes
  // don't need readahead when the file has already been readahead by
  // the parent process, and readahead only really happens for omni.ja,
  // which is used in the parent process.
  //
  // The optimized layout (Central Directory right at offset 4, with no
  // End Of Central Directory record) is specific to our own build-time
  // packaged omni.ja (bug 559961), so only trust it when the caller has
  // independently established that this is in fact our own omni.ja.
  if (aAllowOptimizedLayout && XRE_IsParentProcess() &&
      mFd->mLen > ZIPCENTRAL_SIZE &&
#ifdef MOZ_FIREBLOOD_GECKO
      fb_mod_zip_check_central_sig(startp + centralOffset,
                                   static_cast<uint64_t>(endp - (startp + centralOffset)),
                                   CENTRALSIG) != 0) {
    // Success means optimized jar layout from bug 559961 is in effect
    uint32_t readaheadLength =
        fb_mod_zip_readahead_len(xtolong(startp), mFd->mLen);
    mozilla::PrefetchMemory(const_cast<uint8_t*>(startp), readaheadLength);
  } else {
    uint64_t fb_eocdr_pos = 0;
    if (fb_mod_jar_find_eocdr(startp, static_cast<uint64_t>(endp - startp),
                              ZIPEND_SIZE, ENDSIG, &fb_eocdr_pos) != 0 &&
        fb_eocdr_pos > 0) {
      uint32_t fb_coff = 0;
      if (fb_mod_zip_read_eocdr_central_off(
              startp, static_cast<uint64_t>(endp - startp), fb_eocdr_pos,
              &fb_coff) != 0) {
        centralOffset = fb_coff;
      }
    }
#else
      xtolong(startp + centralOffset) == CENTRALSIG) {
    // Success means optimized jar layout from bug 559961 is in effect
    uint32_t readaheadLength = std::min(xtolong(startp), mFd->mLen);
    mozilla::PrefetchMemory(const_cast<uint8_t*>(startp), readaheadLength);
  } else {
    for (buf = endp - ZIPEND_SIZE; buf > startp; buf--) {
      if (xtolong(buf) == ENDSIG) {
        centralOffset = xtolong(((ZipEnd*)buf)->offset_central_dir);
        break;
      }
    }
#endif
  }

  if (!centralOffset) {
    return NS_ERROR_FILE_CORRUPTED;
  }

  buf = startp + centralOffset;

  // avoid overflow of startp + centralOffset.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za2_ptr_overflow(
          static_cast<uint64_t>(reinterpret_cast<uintptr_t>(buf)),
          static_cast<uint64_t>(reinterpret_cast<uintptr_t>(startp))) != 0) {
#else
  if (buf < startp) {
#endif
    return NS_ERROR_FILE_CORRUPTED;
  }

  //-- Read the central directory headers
  uint32_t sig = 0;
#ifdef MOZ_FIREBLOOD_GECKO
  while ((buf <= endp) &&
         fb_mod_zip_check_central_sig(buf, static_cast<uint64_t>(endp - buf),
                                      CENTRALSIG) != 0) {
#else
  while ((buf + int32_t(sizeof(uint32_t)) > buf) &&
         (buf + int32_t(sizeof(uint32_t)) <= endp) &&
         ((sig = xtolong(buf)) == CENTRALSIG)) {
#endif
    // Make sure there is enough data available.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_mod_za3_central_short(
            static_cast<uint64_t>(reinterpret_cast<uintptr_t>(buf)),
            static_cast<uint64_t>(reinterpret_cast<uintptr_t>(endp)),
            static_cast<uint64_t>(ZIPCENTRAL_SIZE)) != 0) {
#else
    if ((buf > endp) || (endp - buf < ZIPCENTRAL_SIZE)) {
#endif
      return NS_ERROR_FILE_CORRUPTED;
    }

    // Read the fixed-size data.
    ZipCentral* central = (ZipCentral*)buf;

    uint16_t namelen = xtoint(central->filename_len);
    uint16_t extralen = xtoint(central->extrafield_len);
    uint16_t commentlen = xtoint(central->commentfield_len);
#ifdef MOZ_FIREBLOOD_GECKO
    uint32_t diff = 0;
    if (fb_mod_zip_check_central_diff(
            namelen, extralen, commentlen, kMaxNameLength,
            static_cast<uint64_t>(endp - buf), ZIPCENTRAL_SIZE, &diff) == 0) {
      return NS_ERROR_FILE_CORRUPTED;
    }
#else
    uint32_t diff = ZIPCENTRAL_SIZE + namelen + extralen + commentlen;

    // Sanity check variable sizes and refuse to deal with
    // anything too big: it's likely a corrupt archive.
    if (namelen < 1 || namelen > kMaxNameLength) {
      return NS_ERROR_FILE_CORRUPTED;
    }
    if (buf >= buf + diff ||  // No overflow
        buf >= endp - diff) {
      return NS_ERROR_FILE_CORRUPTED;
    }
#endif

    // Point to the next item at the top of loop
    buf += diff;

    nsZipItem* item = CreateZipItem();
    if (!item) return NS_ERROR_OUT_OF_MEMORY;

    item->central = central;
    item->nameLength = namelen;
    item->isSynthetic = false;

    // Add item to file table
#ifdef DEBUG
    nsDependentCSubstring name(item->Name(), namelen);
    LOG(("   %s", PromiseFlatCString(name).get()));
#endif
    uint32_t hash = HashName(item->Name(), namelen);
    item->next = mFiles[hash];
    mFiles[hash] = item;

    sig = 0;
  } /* while reading central directory records */

#ifdef MOZ_FIREBLOOD_GECKO
  sig = (buf <= endp)
            ? fb_mod_zip_read_le32(buf, static_cast<uint64_t>(endp - buf))
            : 0;
#endif
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za3_bad_end_sig(sig, ENDSIG, ENDSIG64) != 0) {
#else
  if (sig != ENDSIG && sig != ENDSIG64) {
#endif
    return NS_ERROR_FILE_CORRUPTED;
  }

  MMAP_FAULT_HANDLER_CATCH(NS_ERROR_FAILURE)
  return NS_OK;
}

//---------------------------------------------
//  nsZipArchive::BuildSynthetics
//---------------------------------------------
nsresult nsZipArchive::BuildSynthetics() {
  mLock.AssertCurrentThreadOwns();

  if (mBuiltSynthetics) return NS_OK;
  mBuiltSynthetics = true;

  MMAP_FAULT_HANDLER_BEGIN_HANDLE(mFd)
  // Create synthetic entries for any missing directories.
  // Do this when all ziptable has scanned to prevent double entries.
  for (auto* item : mFiles) {
    for (; item != nullptr; item = item->next) {
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_mod_za3_is_synthetic(item->isSynthetic ? 1 : 0) != 0) continue;
#else
      if (item->isSynthetic) continue;
#endif

      //-- add entries for directories in the current item's path
      //-- go from end to beginning, because then we can stop trying
      //-- to create diritems if we find that the diritem we want to
      //-- create already exists
      //-- start just before the last char so as to not add the item
      //-- twice if it's a directory
      uint16_t namelen = item->nameLength;
      MOZ_ASSERT(namelen > 0,
                 "Attempt to build synthetic for zero-length entry name!");
      const char* name = item->Name();
#ifdef MOZ_FIREBLOOD_GECKO
      uint16_t cur_dirlen = namelen > 0 ? namelen - 1 : 0;
      while (cur_dirlen > 0) {
        uint16_t dirlen = fb_mod_zip_prev_dir_end(
            reinterpret_cast<const uint8_t*>(name),
            static_cast<uint64_t>(namelen), cur_dirlen);
        if (dirlen == 0) break;
        cur_dirlen = dirlen - 1;
#else
      for (uint16_t dirlen = namelen - 1; dirlen > 0; dirlen--) {
        if (name[dirlen - 1] != '/') continue;

        // The character before this is '/', so if this is also '/' then we
        // have an empty path component. Skip it.
        if (name[dirlen] == '/') continue;
#endif

        // Is the directory already in the file table?
        uint32_t hash = HashName(item->Name(), dirlen);
        bool found = false;
        for (nsZipItem* zi = mFiles[hash]; zi != nullptr; zi = zi->next) {
#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_mod_zip_entry_eq(
                  reinterpret_cast<const uint8_t*>(item->Name()),
                  static_cast<uint64_t>(dirlen),
                  reinterpret_cast<const uint8_t*>(zi->Name()),
                  static_cast<uint64_t>(zi->nameLength)) != 0) {
#else
          if ((dirlen == zi->nameLength) &&
              (0 == memcmp(item->Name(), zi->Name(), dirlen))) {
#endif
            // we've already added this dir and all its parents
            found = true;
            break;
          }
        }
        // if the directory was found, break out of the directory
        // creation loop now that we know all implicit directories
        // are there -- otherwise, start creating the zip item
        if (found) break;

        nsZipItem* diritem = CreateZipItem();
        if (!diritem) return NS_ERROR_OUT_OF_MEMORY;

        // Point to the central record of the original item for the name part.
        diritem->central = item->central;
        diritem->nameLength = dirlen;
        diritem->isSynthetic = true;

        // add diritem to the file table
        diritem->next = mFiles[hash];
        mFiles[hash] = diritem;
      } /* end processing of dirs in item's name */
    }
  }
  MMAP_FAULT_HANDLER_CATCH(NS_ERROR_FAILURE)
  return NS_OK;
}

//---------------------------------------------
// nsZipArchive::GetFD
//---------------------------------------------
nsZipHandle* nsZipArchive::GetFD() const { return mFd.get(); }

//---------------------------------------------
// nsZipArchive::GetDataOffset
// Returns 0 on an error; 0 is not a valid result for any success case
//---------------------------------------------
uint32_t nsZipArchive::GetDataOffset(nsZipItem* aItem) {
  MOZ_ASSERT(aItem);
  MOZ_DIAGNOSTIC_ASSERT(mFd);

  uint32_t offset;
  MMAP_FAULT_HANDLER_BEGIN_HANDLE(mFd)
  //-- read local header to get variable length values and calculate
  //-- the real data offset
  uint32_t len = mFd->mLen;
  MOZ_DIAGNOSTIC_ASSERT(len <= UINT32_MAX, "mLen > 2GB");
  const uint8_t* data = mFd->mFileData;
  offset = aItem->LocalOffset();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za3_local_bad_offset(len, offset,
                                  static_cast<uint32_t>(ZIPLOCAL_SIZE)) != 0) {
#else
  if (len < ZIPLOCAL_SIZE || offset > len - ZIPLOCAL_SIZE) {
#endif
    return 0;
  }
  // Check there's enough space for the signature
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za3_offset_gt_len(offset, mFd->mLen) != 0) {
#else
  if (offset > mFd->mLen) {
#endif
    NS_WARNING("Corrupt local offset in JAR file");
    return 0;
  }

  // -- check signature before using the structure, in case the zip file is
  // corrupt
#ifdef MOZ_FIREBLOOD_GECKO
  uint64_t fb_data_off = 0;
  if (fb_mod_zip_local_data_offset(data, static_cast<uint64_t>(mFd->mLen),
                                   static_cast<uint64_t>(offset), LOCALSIG,
                                   ZIPLOCAL_SIZE, &fb_data_off) == 0) {
    NS_WARNING("Corrupt local/data offset in JAR file");
    return 0;
  }
  offset = static_cast<uint32_t>(fb_data_off);
#else
  ZipLocal* Local = (ZipLocal*)(data + offset);
  if ((xtolong(Local->signature) != LOCALSIG)) return 0;

  //-- NOTE: extralen is different in central header and local header
  //--       for archives created using the Unix "zip" utility. To set
  //--       the offset accurately we need the _local_ extralen.
  offset += ZIPLOCAL_SIZE + xtoint(Local->filename_len) +
            xtoint(Local->extrafield_len);
  // Check data points inside the file.
  if (offset > mFd->mLen) {
    NS_WARNING("Corrupt data offset in JAR file");
    return 0;
  }
#endif

  MMAP_FAULT_HANDLER_CATCH(0)
  // can't be 0
  return offset;
}

//---------------------------------------------
// nsZipArchive::GetData
//---------------------------------------------
const uint8_t* nsZipArchive::GetData(nsZipItem* aItem) {
  MOZ_DIAGNOSTIC_ASSERT(aItem);
  if (!aItem) {
    return nullptr;
  }
  uint32_t offset = GetDataOffset(aItem);

  MMAP_FAULT_HANDLER_BEGIN_HANDLE(mFd)
  // -- check if there is enough source data in the file
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_za3_zero_offset(offset) != 0 ||
      fb_mod_za3_len_lt_size(mFd->mLen, aItem->Size()) != 0 ||
      fb_mod_za3_off_gt_rem(offset, mFd->mLen, aItem->Size()) != 0 ||
      fb_mod_za3_stored_mismatch(aItem->Compression(),
                                 static_cast<uint16_t>(STORED),
                                 aItem->Size(), aItem->RealSize()) != 0 ||
      fb_mod_za3_bad_data_range(offset, mFd->mLen, aItem->Size(),
                                aItem->RealSize(), aItem->Compression(),
                                static_cast<uint16_t>(STORED)) != 0) {
#else
  if (!offset || mFd->mLen < aItem->Size() ||
      offset > mFd->mLen - aItem->Size() ||
      (aItem->Compression() == STORED && aItem->Size() != aItem->RealSize())) {
#endif
    return nullptr;
  }
  MMAP_FAULT_HANDLER_CATCH(nullptr)

  return mFd->mFileData + offset;
}

//---------------------------------------------
// nsZipArchive::SizeOfMapping
//---------------------------------------------
int64_t nsZipArchive::SizeOfMapping() { return mFd ? mFd->SizeOfMapping() : 0; }

//------------------------------------------
// nsZipArchive constructor and destructor
//------------------------------------------

nsZipArchive::nsZipArchive(nsZipHandle* aZipHandle, PRFileDesc* aFd,
                           bool aAllowOptimizedLayout, nsresult& aRv)
    : mRefCnt(0), mFd(aZipHandle), mUseZipLog(false), mBuiltSynthetics(false) {
  // initialize the table to nullptr
  memset(mFiles, 0, sizeof(mFiles));
  MOZ_DIAGNOSTIC_ASSERT(aZipHandle);

  //-- get table of contents for archive
  aRv = BuildFileList(aFd, aAllowOptimizedLayout);
  if (NS_FAILED(aRv)) {
    return;  // whomever created us must destroy us in this case
  }
  if (aZipHandle->mFile && XRE_IsParentProcess()) {
    static char* env = PR_GetEnv("MOZ_JAR_LOG_FILE");
    if (env) {
      mUseZipLog = true;

      zipLog.Init(env);
      // We only log accesses in jar/zip archives within the NS_GRE_DIR
      // and/or the APK on Android. For the former, we log the archive path
      // relative to NS_GRE_DIR, and for the latter, the nested-archive
      // path within the APK. This makes the path match the path of the
      // archives relative to the packaged dist/$APP_NAME directory in a
      // build.
      if (aZipHandle->mFile.IsZip()) {
        // Nested archive, likely omni.ja in APK.
        aZipHandle->mFile.GetPath(mURI);
      } else if (nsDirectoryService::gService) {
        // We can reach here through the initialization of Omnijar from
        // XRE_InitCommandLine, which happens before the directory service
        // is initialized. When that happens, it means the opened archive is
        // the APK, and we don't care to log that one, so we just skip
        // when the directory service is not initialized.
        nsCOMPtr<nsIFile> dir = aZipHandle->mFile.GetBaseFile();
        nsCOMPtr<nsIFile> gre_dir;
        nsAutoCString path;
        if (NS_SUCCEEDED(nsDirectoryService::gService->Get(
                NS_GRE_DIR, NS_GET_IID(nsIFile), getter_AddRefs(gre_dir)))) {
          nsAutoCString leaf;
          nsCOMPtr<nsIFile> parent;
          while (NS_SUCCEEDED(dir->GetNativeLeafName(leaf)) &&
                 NS_SUCCEEDED(dir->GetParent(getter_AddRefs(parent)))) {
            if (!parent) {
              break;
            }
            dir = parent;
            if (path.Length()) {
              path.Insert('/', 0);
            }
            path.Insert(leaf, 0);
            bool equals;
            if (NS_SUCCEEDED(dir->Equals(gre_dir, &equals)) && equals) {
              mURI.Assign(path);
              break;
            }
          }
        }
      }
    }
  }
}

NS_IMPL_ADDREF(nsZipArchive)
NS_IMPL_RELEASE(nsZipArchive)

nsZipArchive::~nsZipArchive() {
  LOG(("Closing nsZipArchive[%p]", this));
  if (mUseZipLog) {
    zipLog.Release();
  }
}

//------------------------------------------
// nsZipFind constructor and destructor
//------------------------------------------

nsZipFind::nsZipFind(nsZipArchive* aZip, char* aPattern, bool aRegExp)
    : mArchive(aZip),
      mPattern(aPattern),
      mItem(nullptr),
      mSlot(0),
      mRegExp(aRegExp) {
  MOZ_COUNT_CTOR(nsZipFind);
  MOZ_ASSERT(mArchive);
}

nsZipFind::~nsZipFind() {
  free(mPattern);

  MOZ_COUNT_DTOR(nsZipFind);
}

//------------------------------------------
// helper functions
//------------------------------------------

/*
 * HashName
 *
 * returns a hash key for the entry name
 */
MOZ_NO_SANITIZE_UNSIGNED_OVERFLOW
static uint32_t HashName(const char* aName, uint16_t len) {
  MOZ_ASSERT(aName != nullptr);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_mod_zip_hash_name(reinterpret_cast<const uint8_t*>(aName),
                              static_cast<uint64_t>(len));
#else
  const uint8_t* p = (const uint8_t*)aName;
  const uint8_t* endp = p + len;
  uint32_t val = 0;
  while (p != endp) {
    val = val * 37 + *p++;
  }

  return (val % ZIP_TABSIZE);
#endif
}

/*
 *  x t o i n t
 *
 *  Converts a two byte ugly endianed integer
 *  to our platform's integer.
 */
static uint16_t xtoint(const uint8_t* ii) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_mod_zip_read_le16(ii, 2);
#else
  return (uint16_t)((ii[0]) | (ii[1] << 8));
#endif
}

/*
 *  x t o l o n g
 *
 *  Converts a four byte ugly endianed integer
 *  to our platform's integer.
 */
static uint32_t xtolong(const uint8_t* ll) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_mod_zip_read_le32(ll, 4);
#else
  return (uint32_t)((ll[0] << 0) | (ll[1] << 8) | (ll[2] << 16) |
                    (ll[3] << 24));
#endif
}

/*
 * GetModTime
 *
 * returns last modification time in microseconds
 */
static PRTime GetModTime(uint16_t aDate, uint16_t aTime) {
  // Note that on DST shift we can't handle correctly the hour that is valid
  // in both DST zones
  PRExplodedTime time;

  time.tm_usec = 0;

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t fb_yr = 0, fb_mo = 0, fb_md = 0, fb_hr = 0, fb_mn = 0, fb_sc = 0;
  fb_mod_zip_dos_to_ymd_hms(aDate, aTime, &fb_yr, &fb_mo, &fb_md, &fb_hr,
                            &fb_mn, &fb_sc);
  time.tm_year = static_cast<PRInt16>(fb_yr);
  time.tm_month = static_cast<PRInt32>(fb_mo);
  time.tm_mday = static_cast<PRInt32>(fb_md);
  time.tm_hour = static_cast<PRInt32>(fb_hr);
  time.tm_min = static_cast<PRInt32>(fb_mn);
  time.tm_sec = static_cast<PRInt32>(fb_sc);
#else
  time.tm_hour = (aTime >> 11) & 0x1F;
  time.tm_min = (aTime >> 5) & 0x3F;
  time.tm_sec = (aTime & 0x1F) * 2;

  time.tm_year = (aDate >> 9) + 1980;
  time.tm_month = ((aDate >> 5) & 0x0F) - 1;
  time.tm_mday = aDate & 0x1F;
#endif

  time.tm_params.tp_gmt_offset = 0;
  time.tm_params.tp_dst_offset = 0;

  PR_NormalizeTime(&time, PR_GMTParameters);
  time.tm_params.tp_gmt_offset = PR_LocalTimeParameters(&time).tp_gmt_offset;
  PR_NormalizeTime(&time, PR_GMTParameters);
  time.tm_params.tp_dst_offset = PR_LocalTimeParameters(&time).tp_dst_offset;

  return PR_ImplodeTime(&time);
}

nsZipItem::nsZipItem()
    : next(nullptr), central(nullptr), nameLength(0), isSynthetic(false) {}

uint32_t nsZipItem::LocalOffset() { return xtolong(central->localhdr_offset); }

uint32_t nsZipItem::Size() { return isSynthetic ? 0 : xtolong(central->size); }

uint32_t nsZipItem::RealSize() {
  return isSynthetic ? 0 : xtolong(central->orglen);
}

uint32_t nsZipItem::CRC32() {
  return isSynthetic ? 0 : xtolong(central->crc32);
}

uint16_t nsZipItem::Date() {
  return isSynthetic ? kSyntheticDate : xtoint(central->date);
}

uint16_t nsZipItem::Time() {
  return isSynthetic ? kSyntheticTime : xtoint(central->time);
}

uint16_t nsZipItem::Compression() {
  return isSynthetic ? STORED : xtoint(central->method);
}

bool nsZipItem::IsDirectory() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_mod_zip_is_dir(
             isSynthetic ? nullptr : reinterpret_cast<const uint8_t*>(Name()),
             static_cast<uint64_t>(nameLength), isSynthetic ? 1 : 0) != 0;
#else
  return isSynthetic || ((nameLength > 0) && ('/' == Name()[nameLength - 1]));
#endif
}

uint16_t nsZipItem::Mode() {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_mod_zip_dos_mode(
      isSynthetic ? 0 : central->external_attributes[2], isSynthetic ? 1 : 0);
#else
  if (isSynthetic) return 0755;
  return ((uint16_t)(central->external_attributes[2]) | 0x100);
#endif
}

const uint8_t* nsZipItem::GetExtraField(uint16_t aTag, uint16_t* aBlockSize) {
  if (isSynthetic) return nullptr;

  const unsigned char* buf =
      ((const unsigned char*)central) + ZIPCENTRAL_SIZE + nameLength;
  uint32_t buflen;

  MMAP_FAULT_HANDLER_BEGIN_BUFFER(central, ZIPCENTRAL_SIZE + nameLength)
  buflen = (uint32_t)xtoint(central->extrafield_len);
  MMAP_FAULT_HANDLER_CATCH(nullptr)

#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t fb_off = 0;
  uint16_t fb_bs = 0;
  int32_t fb_found = 0;
  MMAP_FAULT_HANDLER_BEGIN_BUFFER(buf, buflen)
  fb_found = fb_mod_zip_find_extra_field(buf, buflen, aTag, &fb_off, &fb_bs);
  MMAP_FAULT_HANDLER_CATCH(nullptr)
  if (fb_found != 0) {
    *aBlockSize = fb_bs;
    return buf + fb_off;
  }
  return nullptr;
#else
  uint32_t pos = 0;
  uint16_t tag, blocksize;

  MMAP_FAULT_HANDLER_BEGIN_BUFFER(buf, buflen)
  while (buf && (pos + 4) <= buflen) {
    tag = xtoint(buf + pos);
    blocksize = xtoint(buf + pos + 2);

    if (aTag == tag && (pos + 4 + blocksize) <= buflen) {
      *aBlockSize = blocksize;
      return buf + pos;
    }

    pos += blocksize + 4;
  }
  MMAP_FAULT_HANDLER_CATCH(nullptr)

  return nullptr;
#endif
}

PRTime nsZipItem::LastModTime() {
  if (isSynthetic) return GetModTime(kSyntheticDate, kSyntheticTime);

  // Try to read timestamp from extra field
  uint16_t blocksize;
  const uint8_t* tsField = GetExtraField(EXTENDED_TIMESTAMP_FIELD, &blocksize);
#ifdef MOZ_FIREBLOOD_GECKO
  uint32_t fb_epoch = 0;
  if (tsField && blocksize >= 5 &&
      fb_mod_zip_read_ext_ts_epoch(
          tsField, static_cast<uint64_t>(blocksize) + 4u, &fb_epoch) != 0) {
    return static_cast<PRTime>(fb_epoch) * PR_USEC_PER_SEC;
  }
#else
  if (tsField && blocksize >= 5 && tsField[4] & EXTENDED_TIMESTAMP_MODTIME) {
    return (PRTime)(xtolong(tsField + 5)) * PR_USEC_PER_SEC;
  }
#endif

  return GetModTime(Date(), Time());
}

nsZipCursor::nsZipCursor(nsZipItem* item, nsZipArchive* aZip, uint8_t* aBuf,
                         uint32_t aBufSize, bool doCRC)
    : mItem(item),
      mBuf(aBuf),
      mBufSize(aBufSize),
      mZs(),
      mCRC(0),
      mDoCRC(doCRC) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_zipa3_is_deflated_init(static_cast<int32_t>(mItem->Compression()),
                                    static_cast<int32_t>(DEFLATED)) != 0) {
#else
  if (mItem->Compression() == DEFLATED) {
#endif
#ifdef DEBUG
    nsresult status =
#endif
        gZlibInit(&mZs);
    NS_ASSERTION(status == NS_OK, "Zlib failed to initialize");
    NS_ASSERTION(aBuf, "Must pass in a buffer for DEFLATED nsZipItem");
  }

  mZs.avail_in = item->Size();
  mZs.next_in = (Bytef*)aZip->GetData(item);

  if (doCRC) mCRC = crc32(0L, Z_NULL, 0);
}

nsZipCursor::~nsZipCursor() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_zipa3_is_deflated_fini(static_cast<int32_t>(mItem->Compression()),
                                    static_cast<int32_t>(DEFLATED)) != 0) {
#else
  if (mItem->Compression() == DEFLATED) {
#endif
    inflateEnd(&mZs);
  }
}

uint8_t* nsZipCursor::ReadOrCopy(uint32_t* aBytesRead, bool aCopy) {
  int zerr;
  uint8_t* buf = nullptr;
  bool verifyCRC = true;

  if (!mZs.next_in) return nullptr;
  MMAP_FAULT_HANDLER_BEGIN_BUFFER(mZs.next_in, mZs.avail_in)
#ifdef MOZ_FIREBLOOD_GECKO
  switch (fb_mod_jar_is_stored_or_deflated(mItem->Compression())) {
    case 1:
      *aBytesRead = fb_mod_jar_copy_chunk_len(mZs.avail_in, mBufSize,
                                              aCopy ? 1 : 0);
      if (!aCopy) {
        buf = mZs.next_in;
      } else {
        memcpy(mBuf, mZs.next_in, *aBytesRead);
        buf = mBuf;
      }
      mZs.avail_in -= *aBytesRead;
      mZs.next_in += *aBytesRead;
      break;
    case 2:
      buf = mBuf;
      mZs.next_out = buf;
      mZs.avail_out = mBufSize;

      zerr = inflate(&mZs, Z_PARTIAL_FLUSH);
      if (zerr != Z_OK && zerr != Z_STREAM_END) return nullptr;

      *aBytesRead = mZs.next_out - buf;
      verifyCRC = (zerr == Z_STREAM_END);
      break;
    default:
      return nullptr;
  }
#else
  switch (mItem->Compression()) {
    case STORED:
      if (!aCopy) {
        *aBytesRead = mZs.avail_in;
        buf = mZs.next_in;
        mZs.next_in += mZs.avail_in;
        mZs.avail_in = 0;
      } else {
        *aBytesRead = mZs.avail_in > mBufSize ? mBufSize : mZs.avail_in;
        memcpy(mBuf, mZs.next_in, *aBytesRead);
        buf = mBuf;
        mZs.avail_in -= *aBytesRead;
        mZs.next_in += *aBytesRead;
      }
      break;
    case DEFLATED:
      buf = mBuf;
      mZs.next_out = buf;
      mZs.avail_out = mBufSize;

      zerr = inflate(&mZs, Z_PARTIAL_FLUSH);
      if (zerr != Z_OK && zerr != Z_STREAM_END) return nullptr;

      *aBytesRead = mZs.next_out - buf;
      verifyCRC = (zerr == Z_STREAM_END);
      break;
    default:
      return nullptr;
  }
#endif

  if (mDoCRC) {
    mCRC = crc32(mCRC, (const unsigned char*)buf, *aBytesRead);
    if (verifyCRC && mCRC != mItem->CRC32()) return nullptr;
  }
  MMAP_FAULT_HANDLER_CATCH(nullptr)
  return buf;
}

nsZipItemPtr_base::nsZipItemPtr_base(nsZipArchive* aZip,
                                     const nsACString& aEntryName, bool doCRC)
    : mReturnBuf(nullptr), mReadlen(0) {
  // make sure the ziparchive hangs around
  mZipHandle = aZip->GetFD();

  nsZipItem* item = aZip->GetItem(aEntryName);
  if (!item) return;

  uint32_t size = 0;
  bool compressed = (item->Compression() == DEFLATED);
  if (compressed) {
    size = item->RealSize();
    mAutoBuf = MakeUniqueFallible<uint8_t[]>(size);
    if (!mAutoBuf) {
      return;
    }
  }

  nsZipCursor cursor(item, aZip, mAutoBuf.get(), size, doCRC);
  mReturnBuf = cursor.Read(&mReadlen);
  if (!mReturnBuf) {
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_mod_zipa3_read_size_mismatch(static_cast<uint64_t>(mReadlen),
                                      static_cast<uint64_t>(item->RealSize())) != 0) {
#else
  if (mReadlen != item->RealSize()) {
#endif
    NS_ASSERTION(mReadlen == item->RealSize(), "nsZipCursor underflow");
    mReturnBuf = nullptr;
    return;
  }
}

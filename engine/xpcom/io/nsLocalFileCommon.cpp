/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsLocalFileCommon.h"

#include "mozilla/Try.h"
#include "mozilla/Utf16.h"
#include "nsArray.h"
#include "nsCOMPtr.h"
#include "nsCRT.h"
#include "nsLocalFile.h"  // includes platform-specific headers
#include "nsNativeCharsetUtils.h"
#include "nsPrintfCString.h"
#include "nsReadableUtils.h"
#include "nsString.h"
#include "nsUTF8Utils.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#ifdef XP_WIN
#  include <string.h>
#else
#  include <limits.h>
#endif

// Extensions that should be considered 'executable', ie will not allow users
// to open immediately without first saving to disk, and potentially provoke
// other warnings. PLEASE read the longer comment in
// toolkit/components/reputationservice/ApplicationReputation.cpp
// before modifying this list!
// If you update this list, make sure to update the length of sExecutableExts
// in nsLocalFileCommmon.h.
/* static */
const char* const sExecutableExts[] = {
    // clang-format off
  ".accda",       // MS Access database
  ".accdb",       // MS Access database
  ".accde",       // MS Access database
  ".accdr",       // MS Access database
  ".ad",
  ".ade",         // access project extension
  ".adp",
  ".afploc",      // Apple Filing Protocol Location
  ".air",         // Adobe AIR installer
  ".app",         // executable application
  ".appcontent-ms",
  ".application", // from bug 348763
  ".appref-ms",   // ClickOnce link
  ".appx",
  ".appxbundle",
  ".asp",
  ".atloc",       // Appletalk Location
  ".bas",
  ".bat",
  ".cer",         // Signed certificate file
  ".chm",
  ".cmd",
  ".com",
  ".command",     // Mac script
  ".cpl",
  ".crt",
  ".der",
  ".diagcab",     // Windows archive
  ".exe",
  ".fileloc",     // Apple finder internet location data file
  ".ftploc",      // Apple FTP Location
  ".fxp",         // FoxPro compiled app
  ".hlp",
  ".hta",
  ".inetloc",     // Apple finder internet location data file
  ".inf",
  ".ins",
  ".isp",
  ".jar",         // java application bundle
#ifndef MOZ_ESR
  ".jnlp",
#endif
  ".js",
  ".jse",
  ".library-ms",  // Windows Library Files
  ".lnk",
  ".mad",         // Access Module Shortcut
  ".maf",         // Access
  ".mag",         // Access Diagram Shortcut
  ".mam",         // Access Macro Shortcut
  ".maq",         // Access Query Shortcut
  ".mar",         // Access Report Shortcut
  ".mas",         // Access Stored Procedure
  ".mat",         // Access Table Shortcut
  ".mau",         // Media Attachment Unit
  ".mav",         // Access View Shortcut
  ".maw",         // Access Data Access Page
  ".mda",         // Access Add-in, MDA Access 2 Workgroup
  ".mdb",
  ".mde",
  ".mdt",         // Access Add-in Data
  ".mdw",         // Access Workgroup Information
  ".mdz",         // Access Wizard Template
  ".msc",
  ".msh",         // Microsoft Shell
  ".msh1",        // Microsoft Shell
  ".msh1xml",     // Microsoft Shell
  ".msh2",        // Microsoft Shell
  ".msh2xml",     // Microsoft Shell
  ".mshxml",      // Microsoft Shell
  ".msi",
  ".msix",
  ".msixbundle",
  ".msp",
  ".mst",
  ".ops",         // Office Profile Settings
  ".pcd",
  ".pif",
  ".plg",         // Developer Studio Build Log
  ".prf",         // windows system file
  ".prg",
  ".pst",
  ".reg",
  ".scf",         // Windows explorer command
  ".scr",
  ".sct",
  ".search-ms",           // Windows Saved Search
  ".searchConnector-ms",  // Windows Search Connector
  ".settingcontent-ms",
  ".shb",
  ".shs",
  ".terminal",    // macOS terminal files
  ".url",
  ".vb",
  ".vbe",
  ".vbs",
  ".vdx",
  ".vsd",
  ".vsdm",
  ".vsdx",
  ".vsmacros",    // Visual Studio .NET Binary-based Macro Project
  ".vss",
  ".vssm",
  ".vssx",
  ".vst",
  ".vstm",
  ".vstx",
  ".vsw",
  ".vsx",
  ".vtx",
  ".webloc",       // MacOS website location file
  ".ws",
  ".wsc",
  ".wsf",
  ".wsh",
  ".xll",         // MS Excel dynamic link library
  ".xrm-ms"
    // clang-format on
};

nsresult NS_NewLocalFileWithFile(nsIFile* aFile, nsIFile** aResult) {
  nsCOMPtr<nsIFile> file = new nsLocalFile();
  MOZ_TRY(file->InitWithFile(aFile));
  file.forget(aResult);
  return NS_OK;
}

nsresult NS_NewLocalFileWithRelativeDescriptor(nsIFile* aFromFile,
                                               const nsACString& aRelativeDesc,
                                               nsIFile** aResult) {
  nsCOMPtr<nsIFile> file = new nsLocalFile();
  MOZ_TRY(file->SetRelativeDescriptor(aFromFile, aRelativeDesc));
  file.forget(aResult);
  return NS_OK;
}

nsresult NS_NewLocalFileWithPersistentDescriptor(
    const nsACString& aPersistentDescriptor, nsIFile** aResult) {
  nsCOMPtr<nsIFile> file = new nsLocalFile();
  MOZ_TRY(file->SetPersistentDescriptor(aPersistentDescriptor));
  file.forget(aResult);
  return NS_OK;
}

#if !defined(XP_WIN)
NS_IMETHODIMP
nsLocalFile::InitWithFile(nsIFile* aFile) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_lfile_has_arg(aFile ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aFile)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  nsAutoCString path;
  aFile->GetNativePath(path);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfile_is_empty(path.IsEmpty() ? 1u : 0u) != 0u) {
#else
  if (path.IsEmpty()) {
#endif
    return NS_ERROR_INVALID_ARG;
  }
  return InitWithNativePath(path);
}
#endif

// Maximum path and filename lengths, leaving space for a terminating null
// character, a dash, and a four-digit sequence, e.g. "-9999\0"
#ifdef XP_WIN
static constexpr int32_t kMaxUniquePathLength = MAX_PATH - 6;
#else
static constexpr int32_t kMaxUniquePathLength = PATH_MAX - 6;
#endif

// 255 - "-NNNN"
static constexpr int32_t kMaxUniqueFilenameLength = 250;

NS_IMETHODIMP
nsLocalFile::CreateUnique(uint32_t aType, uint32_t aAttributes) {
  nsresult rv;

  auto FailedBecauseExists = [&](nsresult aRv) {
    if (aRv == NS_ERROR_FILE_ACCESS_DENIED) {
      bool exists;
      return NS_SUCCEEDED(Exists(&exists)) && exists;
    }
    return aRv == NS_ERROR_FILE_ALREADY_EXISTS;
  };

#ifdef XP_WIN
  nsAutoString path, leafName, rootName, suffix;
  rv = GetPath(path);
#else
  nsAutoCString path, leafName, rootName, suffix;
  rv = GetNativePath(path);
#endif
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfc2_path_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif

#ifdef XP_WIN
  rv = GetLeafName(leafName);
  if (NS_FAILED(rv)) {
    return rv;
  }

  const int32_t lastDot = leafName.RFindChar(char16_t('.'));
#else
  rv = GetNativeLeafName(leafName);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfc2_leaf_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t lastDot = -1;
  for (int32_t i = static_cast<int32_t>(leafName.Length()) - 1; i >= 0; --i) {
    if (fb_xpcom_lfile_is_dot_char(static_cast<uint8_t>(leafName[i])) != 0u) {
      lastDot = i;
      break;
    }
  }
#else
  const int32_t lastDot = leafName.RFindChar('.');
#endif
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  int32_t pathHeadroom = fb_xpcom_lfile2_headroom(
      kMaxUniquePathLength, static_cast<int32_t>(path.Length()));
  int32_t leafHeadroom = fb_xpcom_lfile2_leaf_headroom(
      kMaxUniqueFilenameLength, static_cast<int32_t>(leafName.Length()));
#else
  int32_t pathHeadroom =
      kMaxUniquePathLength - static_cast<int32_t>(path.Length());
  int32_t leafHeadroom =
      kMaxUniqueFilenameLength - static_cast<int32_t>(leafName.Length());
#endif

  // If there is no need for truncation see if we can just create the file as is
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfile2_has_headroom(pathHeadroom, leafHeadroom) != 0u) {
#else
  if (pathHeadroom >= 0 && leafHeadroom >= 0) {
#endif
    rv = Create(aType, aAttributes);
    if (!FailedBecauseExists(rv)) {
      return rv;
    }
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfile2_is_not_found(lastDot, kNotFound) != 0u) {
#else
  if (lastDot == kNotFound) {
#endif
    rootName = leafName;
  } else {
    suffix = Substring(leafName, lastDot);       // include '.'
    rootName = Substring(leafName, 0, lastDot);  // strip suffix and dot
  }

  // A negative number means it's already over the limit so we need to trim
  // characters from the root to make room.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfile2_needs_trunc(pathHeadroom, leafHeadroom) != 0u) {
#else
  if (pathHeadroom < 0 || leafHeadroom < 0) {
#endif
#ifdef MOZ_FIREBLOOD_GECKO
    int32_t maxRootLength = fb_xpcom_unique_max_root_len(
        static_cast<int32_t>(rootName.Length()), pathHeadroom, leafHeadroom);
#else
    int32_t maxRootPerPathLimit =
        static_cast<int32_t>(rootName.Length()) + pathHeadroom;
    int32_t maxRootPerLeafLimit =
        static_cast<int32_t>(rootName.Length()) + leafHeadroom;

    int32_t maxRootLength = std::min(maxRootPerPathLimit, maxRootPerLeafLimit);
#endif

    // We cannot create an item inside a directory whose name is too long.
    // Also, ensure that at least one character remains after we truncate
    // the root name, as we don't want to end up with an empty leaf name.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_lfile2_root_too_short(maxRootLength) != 0u) {
#else
    if (maxRootLength < 2) {
#endif
      return NS_ERROR_FILE_UNRECOGNIZED_PATH;
    }

#ifdef XP_WIN
    // ensure that we don't cut the name in mid-UTF16-character
    rootName.SetLength(mozilla::IsLowSurrogate(rootName[maxRootLength])
                           ? maxRootLength - 1
                           : maxRootLength);
    SetLeafName(rootName + suffix);
#else
    if (NS_IsNativeUTF8()) {
      // ensure that we don't cut the name in mid-UTF8-character
      // (assume the name is valid UTF8 to begin with)
      while (UTF8traits::isInSeq(rootName[maxRootLength])) {
        --maxRootLength;
      }

      // Another check to avoid ending up with an empty leaf name.
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_lfile2_empty_leaf(maxRootLength,
                                     suffix.IsEmpty() ? 1u : 0u) != 0u) {
#else
      if (maxRootLength == 0 && suffix.IsEmpty()) {
#endif
        return NS_ERROR_FILE_UNRECOGNIZED_PATH;
      }
    }

    rootName.SetLength(maxRootLength);
    SetNativeLeafName(rootName + suffix);
#endif
    nsresult rvCreate = Create(aType, aAttributes);
    if (!FailedBecauseExists(rvCreate)) {
      return rvCreate;
    }
  }

  for (int indx = 1; indx < 10000; ++indx) {
    // start with "Picture-1.jpg" after "Picture.jpg" exists
#ifdef XP_WIN
    SetLeafName(rootName +
                NS_ConvertASCIItoUTF16(nsPrintfCString("-%d", indx)) + suffix);
#else
    SetNativeLeafName(rootName + nsPrintfCString("-%d", indx) + suffix);
#endif
    rv = Create(aType, aAttributes);
    if (NS_SUCCEEDED(rv) || !FailedBecauseExists(rv)) {
      return rv;
    }
  }

  // The disk is full, sort of
  return NS_ERROR_FILE_TOO_BIG;
}

#if defined(XP_WIN)
static const char16_t kPathSeparatorChar = '\\';
#elif defined(XP_UNIX)
static const char16_t kPathSeparatorChar = '/';
#else
#  error Need to define file path separator for your platform
#endif

static void SplitPath(char16_t* aPath, nsTArray<char16_t*>& aNodeArray) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfile2_is_root_nul(static_cast<uint16_t>(*aPath)) != 0u) {
#else
  if (*aPath == 0) {
#endif
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfile2_is_sep(static_cast<uint16_t>(*aPath),
                             static_cast<uint16_t>(kPathSeparatorChar)) != 0u) {
#else
  if (*aPath == kPathSeparatorChar) {
#endif
    aPath++;
  }
  aNodeArray.AppendElement(aPath);

  for (char16_t* cp = aPath; *cp != 0; ++cp) {
    if (*cp == kPathSeparatorChar) {
      *cp++ = 0;
      if (*cp == 0) {
        break;
      }
      aNodeArray.AppendElement(cp);
    }
  }
}

NS_IMETHODIMP
nsLocalFile::GetRelativeDescriptor(nsIFile* aFromFile, nsACString& aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_lfile2_rel_has_from(aFromFile ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aFromFile)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  //
  // aResult will be UTF-8 encoded
  //

  nsresult rv;
  aResult.Truncate(0);

  nsAutoString thisPath, fromPath;
  AutoTArray<char16_t*, 32> thisNodes;
  AutoTArray<char16_t*, 32> fromNodes;

  rv = GetPath(thisPath);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfc2_rel_this_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
  rv = aFromFile->GetPath(fromPath);
  if (fb_xpcom_lfc2_rel_from_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
  rv = aFromFile->GetPath(fromPath);
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif

#ifdef XP_WIN
  // Ignore string parsing disable prefix on Windows
  // https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file#short-vs-long-names
  static constexpr nsLiteralString kPrefix = u"\\\\?\\"_ns;
  if (StringBeginsWith(thisPath, kPrefix)) {
    thisPath.Cut(0, kPrefix.Length());
  }
  if (StringBeginsWith(fromPath, kPrefix)) {
    fromPath.Cut(0, kPrefix.Length());
  }
#endif

  // get raw pointer to mutable string buffer
  char16_t* thisPathPtr = thisPath.BeginWriting();
  char16_t* fromPathPtr = fromPath.BeginWriting();

  SplitPath(thisPathPtr, thisNodes);
  SplitPath(fromPathPtr, fromNodes);

  size_t nodeIndex;
  for (nodeIndex = 0;
       nodeIndex < thisNodes.Length() && nodeIndex < fromNodes.Length();
       ++nodeIndex) {
#ifdef XP_WIN
    if (_wcsicmp(char16ptr_t(thisNodes[nodeIndex]),
                 char16ptr_t(fromNodes[nodeIndex]))) {
      break;
    }
#else
    if (nsCRT::strcmp(thisNodes[nodeIndex], fromNodes[nodeIndex])) {
      break;
    }
#endif
  }

  size_t branchIndex = nodeIndex;
  for (nodeIndex = branchIndex; nodeIndex < fromNodes.Length(); ++nodeIndex) {
    aResult.AppendLiteral("../");
  }
  StringJoinAppend(aResult, "/"_ns, mozilla::Span{thisNodes}.From(branchIndex),
                   [](nsACString& dest, const auto& thisNode) {
                     // XXX(Bug 1682869) We wouldn't need to reconstruct a
                     // nsDependentString here if SplitPath already returned
                     // nsDependentString. In fact, it seems SplitPath might be
                     // replaced by ParseString?
                     AppendUTF16toUTF8(nsDependentString{thisNode}, dest);
                   });

  return NS_OK;
}

NS_IMETHODIMP
nsLocalFile::SetRelativeDescriptor(nsIFile* aFromFile,
                                   const nsACString& aRelativeDesc) {
  constexpr auto kParentDirStr = "../"_ns;

  nsCOMPtr<nsIFile> targetFile;
  nsresult rv = aFromFile->Clone(getter_AddRefs(targetFile));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_lfc2_setrel_cl_fail(static_cast<uint32_t>(rv)) != 0) {
    return rv;
  }
#else
  if (NS_FAILED(rv)) {
    return rv;
  }
#endif

  //
  // aRelativeDesc is UTF-8 encoded
  //

  nsCString::const_iterator strBegin, strEnd;
  aRelativeDesc.BeginReading(strBegin);
  aRelativeDesc.EndReading(strEnd);

  nsCString::const_iterator nodeBegin(strBegin), nodeEnd(strEnd);
  nsCString::const_iterator pos(strBegin);

  nsCOMPtr<nsIFile> parentDir;
  while (FindInReadable(kParentDirStr, nodeBegin, nodeEnd)) {
    rv = targetFile->GetParent(getter_AddRefs(parentDir));
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_lfc2_setrel_par_fail(static_cast<uint32_t>(rv)) != 0) {
      return rv;
    }
    if (fb_xpcom_lfc2_setrel_no_par(parentDir ? 1 : 0) != 0) {
      return NS_ERROR_FILE_UNRECOGNIZED_PATH;
    }
#else
    if (NS_FAILED(rv)) {
      return rv;
    }
    if (!parentDir) {
      return NS_ERROR_FILE_UNRECOGNIZED_PATH;
    }
#endif
    targetFile = parentDir;

    nodeBegin = nodeEnd;
    pos = nodeEnd;
    nodeEnd = strEnd;
  }

  nodeBegin = nodeEnd = pos;
  while (nodeEnd != strEnd) {
    FindCharInReadable('/', nodeEnd, strEnd);
    targetFile->Append(NS_ConvertUTF8toUTF16(Substring(nodeBegin, nodeEnd)));
    if (nodeEnd != strEnd) {  // If there's more left in the string, inc over
                              // the '/' nodeEnd is on.
      ++nodeEnd;
    }
    nodeBegin = nodeEnd;
  }

  return InitWithFile(targetFile);
}

NS_IMETHODIMP
nsLocalFile::GetRelativePath(nsIFile* aFromFile, nsACString& aResult) {
  return GetRelativeDescriptor(aFromFile, aResult);
}

NS_IMETHODIMP
nsLocalFile::SetRelativePath(nsIFile* aFromFile,
                             const nsACString& aRelativePath) {
  return SetRelativeDescriptor(aFromFile, aRelativePath);
}

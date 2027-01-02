/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsDirectoryService.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

#include "mozilla/ProfilerMarkers.h"
#include "mozilla/SimpleEnumerator.h"
#include "nsArrayEnumerator.h"
#include "nsCOMArray.h"
#include "nsCOMPtr.h"
#include "nsDebug.h"
#include "nsEnumeratorUtils.h"
#include "nsGkAtoms.h"
#include "nsICategoryManager.h"
#include "nsISimpleEnumerator.h"
#include "nsLocalFile.h"
#include "nsThreadUtils.h"

#if defined(XP_WIN)
#  include <shlobj.h>
#  include <stdlib.h>
#  include <windows.h>
#elif defined(XP_UNIX)
#  include <stdlib.h>
#  include <sys/param.h>
#  include <unistd.h>

#  include "prenv.h"
#endif

#include "BinaryPath.h"
#include "SpecialSystemDirectory.h"
#include "nsAppFileLocationProvider.h"

using namespace mozilla;

nsresult nsDirectoryService::GetCurrentProcessDirectory(nsIFile** aFile) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_dirsvc2_has_arg(aFile ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aFile)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }
  *aFile = nullptr;

  //  Set the component registry location:
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dirsvc2_has_service(gService ? 1u : 0u) == 0u) {
#else
  if (!gService) {
#endif
    return NS_ERROR_FAILURE;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dirsvc2_need_cur_proc(mXCurProcD ? 1u : 0u) != 0u) {
#else
  if (!mXCurProcD) {
#endif
#if defined(ANDROID)
    // Some callers relying on this fallback make assumptions that don't
    // hold on Android for BinaryPath::GetFile, so use GRE_HOME instead.
    const char* greHome = getenv("GRE_HOME");
    if (!greHome) {
      return NS_ERROR_FAILURE;
    }
    nsresult rv = NS_NewNativeLocalFile(nsDependentCString(greHome),
                                        getter_AddRefs(mXCurProcD));
    if (NS_FAILED(rv)) {
      return rv;
    }
#else
    nsCOMPtr<nsIFile> file;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_dir4_bin_get_ok(
            static_cast<uint32_t>(BinaryPath::GetFile(getter_AddRefs(file)))) !=
        0u) {
      nsresult rv = file->GetParent(getter_AddRefs(mXCurProcD));
      if (fb_xpcom_dir4_parent_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
    if (NS_SUCCEEDED(BinaryPath::GetFile(getter_AddRefs(file)))) {
      nsresult rv = file->GetParent(getter_AddRefs(mXCurProcD));
      if (NS_FAILED(rv)) {
#endif
        return rv;
      }
    }
#endif
  }
  return mXCurProcD->Clone(aFile);
}

StaticRefPtr<nsDirectoryService> nsDirectoryService::gService;

nsresult nsDirectoryService::Create(REFNSIID aIID, void** aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_dirsvc2_create_has_out(aResult ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aResult)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dirsvc2_create_has_svc(gService ? 1u : 0u) == 0u) {
#else
  if (!gService) {
#endif
    return NS_ERROR_NOT_INITIALIZED;
  }

  return gService->QueryInterface(aIID, aResult);
}

NS_IMETHODIMP
nsDirectoryService::Init() {
  MOZ_ASSERT_UNREACHABLE("nsDirectoryService::Init() for internal use only!");
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_dir4_init_ok());
#else
  return NS_OK;
#endif
}

void nsDirectoryService::RealInit() {
  NS_ASSERTION(!gService,
               "nsDirectoryService::RealInit Mustn't initialize twice!");

  gService = new nsDirectoryService();

  // Let the list hold the only reference to the provider.
  nsAppFileLocationProvider* defaultProvider = new nsAppFileLocationProvider;
  gService->mProviders.AppendElement(defaultProvider);
}

nsDirectoryService::~nsDirectoryService() = default;

NS_IMPL_ISUPPORTS(nsDirectoryService, nsIProperties, nsIDirectoryService,
                  nsIDirectoryServiceProvider, nsIDirectoryServiceProvider2)

NS_IMETHODIMP
nsDirectoryService::Undefine(const char* aProp) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_dirsvc2_undef_has_prop(aProp ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aProp)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  nsDependentCString key(aProp);
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_dirsvc_undef_rv(
      mHashtable.Remove(key) ? 1u : 0u,
      static_cast<uint32_t>(NS_ERROR_FAILURE)));
#else
  return mHashtable.Remove(key) ? NS_OK : NS_ERROR_FAILURE;
#endif
}

NS_IMETHODIMP
nsDirectoryService::GetKeys(nsTArray<nsCString>& aKeys) {
#ifdef MOZ_FIREBLOOD_GECKO
  return static_cast<nsresult>(fb_xpcom_dir4_get_keys_unimpl(
      static_cast<uint32_t>(NS_ERROR_NOT_IMPLEMENTED)));
#else
  return NS_ERROR_NOT_IMPLEMENTED;
#endif
}

struct MOZ_STACK_CLASS FileData {
  FileData(const char* aProperty, const nsIID& aUUID)
      : property(aProperty), data(nullptr), persistent(true), uuid(aUUID) {}

  const char* property;
  nsCOMPtr<nsISupports> data;
  bool persistent;
  const nsIID& uuid;
};

static bool FindProviderFile(nsIDirectoryServiceProvider* aElement,
                             FileData* aData) {
  nsresult rv;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_is_enum_iid(
          aData->uuid.Equals(NS_GET_IID(nsISimpleEnumerator)) ? 1u : 0u) !=
      0u) {
#else
  if (aData->uuid.Equals(NS_GET_IID(nsISimpleEnumerator))) {
#endif
    // Not all providers implement this iface
    nsCOMPtr<nsIDirectoryServiceProvider2> prov2 = do_QueryInterface(aElement);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_dir4_has_prov2(prov2 ? 1u : 0u) != 0u) {
#else
    if (prov2) {
#endif
      nsCOMPtr<nsISimpleEnumerator> newFiles;
      rv = prov2->GetFiles(aData->property, getter_AddRefs(newFiles));
#ifdef MOZ_FIREBLOOD_GECKO
      if (fb_xpcom_dir4_got_new_files(static_cast<uint32_t>(rv),
                                      newFiles ? 1u : 0u) != 0u) {
        if (fb_xpcom_dir4_has_existing(aData->data ? 1u : 0u) != 0u) {
#else
      if (NS_SUCCEEDED(rv) && newFiles) {
        if (aData->data) {
#endif
          nsCOMPtr<nsISimpleEnumerator> unionFiles;

          NS_NewUnionEnumerator(getter_AddRefs(unionFiles),
                                (nsISimpleEnumerator*)aData->data.get(),
                                newFiles);

#ifdef MOZ_FIREBLOOD_GECKO
          if (fb_xpcom_dir4_has_union(unionFiles ? 1u : 0u) != 0u) {
#else
          if (unionFiles) {
#endif
            unionFiles.swap(*(nsISimpleEnumerator**)&aData->data);
          }
        } else {
          aData->data = newFiles;
        }

        aData->persistent = false;  // Enumerators can never be persistent
#ifdef MOZ_FIREBLOOD_GECKO
        return fb_xpcom_dirsvc_is_aggregate(
                   static_cast<uint32_t>(rv),
                   static_cast<uint32_t>(NS_SUCCESS_AGGREGATE_RESULT)) != 0u;
#else
        return rv == NS_SUCCESS_AGGREGATE_RESULT;
#endif
      }
    }
  } else {
    rv = aElement->GetFile(aData->property, &aData->persistent,
                           (nsIFile**)&aData->data);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_dirsvc_should_stop(NS_SUCCEEDED(rv) ? 1u : 0u,
                                    aData->data ? 1u : 0u) != 0u) {
#else
    if (NS_SUCCEEDED(rv) && aData->data) {
#endif
      return false;
    }
  }

  return true;
}

NS_IMETHODIMP
nsDirectoryService::Get(const char* aProp, const nsIID& aUuid, void** aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_dirsvc2_get_has_prop(aProp ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aProp)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  MOZ_ASSERT(NS_IsMainThread(), "Do not call dirsvc::get on non-main threads!");

  nsDependentCString key(aProp);
  AUTO_PROFILER_MARKER_TEXT("nsDirectoryService::Get", OTHER,
                            MarkerStack::Capture(), key);

  nsCOMPtr<nsIFile> cachedFile = mHashtable.Get(key);

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_cached(cachedFile ? 1u : 0u) != 0u) {
#else
  if (cachedFile) {
#endif
    nsCOMPtr<nsIFile> cloneFile;
    cachedFile->Clone(getter_AddRefs(cloneFile));
    return cloneFile->QueryInterface(aUuid, aResult);
  }

  // it is not one of our defaults, lets check any providers
  FileData fileData(aProp, aUuid);

#ifdef MOZ_FIREBLOOD_GECKO
  for (int32_t i = mProviders.Length() - 1; fb_xpcom_dir4_prov_idx_ge0(i) != 0u;
       i--) {
    if (fb_xpcom_dir4_prov_stopped(
            FindProviderFile(mProviders[i], &fileData) ? 1u : 0u) != 0u) {
#else
  for (int32_t i = mProviders.Length() - 1; i >= 0; i--) {
    if (!FindProviderFile(mProviders[i], &fileData)) {
#endif
      break;
    }
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_file_data(fileData.data ? 1u : 0u) != 0u) {
    if (fb_xpcom_dir4_is_persistent(fileData.persistent ? 1u : 0u) != 0u) {
#else
  if (fileData.data) {
    if (fileData.persistent) {
#endif
      Set(aProp, static_cast<nsIFile*>(fileData.data.get()));
    }
    nsresult rv = (fileData.data)->QueryInterface(aUuid, aResult);
    fileData.data = nullptr;  // AddRef occurs in FindProviderFile()
    return rv;
  }

  FindProviderFile(static_cast<nsIDirectoryServiceProvider*>(this), &fileData);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_self_data(fileData.data ? 1u : 0u) != 0u) {
    if (fb_xpcom_dir4_self_persistent(fileData.persistent ? 1u : 0u) != 0u) {
#else
  if (fileData.data) {
    if (fileData.persistent) {
#endif
      Set(aProp, static_cast<nsIFile*>(fileData.data.get()));
    }
    nsresult rv = (fileData.data)->QueryInterface(aUuid, aResult);
    fileData.data = nullptr;  // AddRef occurs in FindProviderFile()
    return rv;
  }

  return NS_ERROR_FAILURE;
}

NS_IMETHODIMP
nsDirectoryService::Set(const char* aProp, nsISupports* aValue) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_dirsvc2_set_has_prop(aProp ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aProp)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dirsvc2_set_has_val(aValue ? 1u : 0u) == 0u) {
#else
  if (!aValue) {
#endif
    return NS_ERROR_FAILURE;
  }

  const nsDependentCString key(aProp);
  return mHashtable.WithEntryHandle(key, [&](auto&& entry) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_dir4_set_missing_entry(entry ? 1u : 0u) != 0u) {
      nsCOMPtr<nsIFile> ourFile = do_QueryInterface(aValue);
      if (fb_xpcom_dir4_set_has_file(ourFile ? 1u : 0u) != 0u) {
#else
    if (!entry) {
      nsCOMPtr<nsIFile> ourFile = do_QueryInterface(aValue);
      if (ourFile) {
#endif
        nsCOMPtr<nsIFile> cloneFile;
        ourFile->Clone(getter_AddRefs(cloneFile));
        entry.Insert(std::move(cloneFile));
        return NS_OK;
      }
    }
    return NS_ERROR_FAILURE;
  });
}

NS_IMETHODIMP
nsDirectoryService::Has(const char* aProp, bool* aResult) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (NS_WARN_IF(fb_xpcom_dirsvc2_has_prop_arg(aProp ? 1u : 0u) == 0u)) {
#else
  if (NS_WARN_IF(!aProp)) {
#endif
    return NS_ERROR_INVALID_ARG;
  }

  *aResult = false;
  nsCOMPtr<nsIFile> value;
  nsresult rv = Get(aProp, NS_GET_IID(nsIFile), getter_AddRefs(value));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_get_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    return NS_OK;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_val_ptr(value ? 1u : 0u) != 0u) {
#else
  if (value) {
#endif
    *aResult = true;
  }

  return rv;
}

NS_IMETHODIMP
nsDirectoryService::RegisterProvider(nsIDirectoryServiceProvider* aProv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_reg_has_prov(aProv ? 1u : 0u) == 0u) {
#else
  if (!aProv) {
#endif
    return NS_ERROR_FAILURE;
  }

  mProviders.AppendElement(aProv);
  return NS_OK;
}

void nsDirectoryService::RegisterCategoryProviders() {
  nsCOMPtr<nsICategoryManager> catman(
      do_GetService(NS_CATEGORYMANAGER_CONTRACTID));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_catman(catman ? 1u : 0u) == 0u) {
#else
  if (!catman) {
#endif
    return;
  }

  nsCOMPtr<nsISimpleEnumerator> entries;
  catman->EnumerateCategory(XPCOM_DIRECTORY_PROVIDER_CATEGORY,
                            getter_AddRefs(entries));

  for (auto& categoryEntry : SimpleEnumerator<nsICategoryEntry>(entries)) {
    nsAutoCString contractID;
    categoryEntry->GetValue(contractID);

    if (nsCOMPtr<nsIDirectoryServiceProvider> provider =
            do_GetService(contractID.get());
#ifdef MOZ_FIREBLOOD_GECKO
        fb_xpcom_dir4_cat_has_prov(provider ? 1u : 0u) != 0u) {
#else
        provider) {
#endif
      RegisterProvider(provider);
    }
  }
}

NS_IMETHODIMP
nsDirectoryService::UnregisterProvider(nsIDirectoryServiceProvider* aProv) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_unreg_has_prov(aProv ? 1u : 0u) == 0u) {
#else
  if (!aProv) {
#endif
    return NS_ERROR_FAILURE;
  }

  mProviders.RemoveElement(aProv);
  return NS_OK;
}

// This is meant to be a place of xpcom or system specific file locations,
// not application specific locations. If you need the latter, register a
// callback for your application.

NS_IMETHODIMP
nsDirectoryService::GetFile(const char* aProp, bool* aPersistent,
                            nsIFile** aResult) {
  nsCOMPtr<nsIFile> localFile;
  nsresult rv = NS_ERROR_FAILURE;

  *aResult = nullptr;
  *aPersistent = true;

  RefPtr<nsAtom> inAtom = NS_Atomize(aProp);

  // check to see if it is one of our defaults

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_is_cur_proc(
          inAtom == nsGkAtoms::DirectoryService_CurrentProcess ? 1u : 0u,
          inAtom == nsGkAtoms::DirectoryService_OS_CurrentProcessDirectory ? 1u
                                                                           : 0u) !=
      0u) {
#else
  if (inAtom == nsGkAtoms::DirectoryService_CurrentProcess ||
      inAtom == nsGkAtoms::DirectoryService_OS_CurrentProcessDirectory) {
#endif
    rv = GetCurrentProcessDirectory(getter_AddRefs(localFile));
  }

  // Unless otherwise set, the core pieces of the GRE exist
  // in the current process directory.
#ifdef MOZ_FIREBLOOD_GECKO
  else if (fb_xpcom_dir4_is_gre_dir(
               inAtom == nsGkAtoms::DirectoryService_GRE_Directory ? 1u : 0u,
               inAtom == nsGkAtoms::DirectoryService_GRE_BinDirectory ? 1u
                                                                      : 0u) !=
           0u) {
#else
  else if (inAtom == nsGkAtoms::DirectoryService_GRE_Directory ||
           inAtom == nsGkAtoms::DirectoryService_GRE_BinDirectory) {
#endif
    rv = GetCurrentProcessDirectory(getter_AddRefs(localFile));
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_xpcom_dir4_is_tmp_dir(
                 inAtom == nsGkAtoms::DirectoryService_OS_TemporaryDirectory
                     ? 1u
                     : 0u) != 0u) {
#else
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_TemporaryDirectory) {
#endif
    rv = GetSpecialSystemDirectory(OS_TemporaryDirectory,
                                   getter_AddRefs(localFile));
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_xpcom_dir4_is_cwd_dir(
                 inAtom == nsGkAtoms::DirectoryService_OS_CurrentWorkingDirectory
                     ? 1u
                     : 0u) != 0u) {
#else
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_CurrentWorkingDirectory) {
#endif
    rv = GetSpecialSystemDirectory(OS_CurrentWorkingDirectory,
                                   getter_AddRefs(localFile));
  }
#if defined(MOZ_WIDGET_COCOA)
  else if (inAtom == nsGkAtoms::DirectoryService_SystemDirectory) {
    rv = GetSpecialSystemDirectory(Mac_SystemDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_UserLibDirectory) {
    rv = GetSpecialSystemDirectory(Mac_UserLibDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::Home) {
    rv =
        GetSpecialSystemDirectory(Mac_HomeDirectory, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_DefaultDownloadDirectory) {
    rv = GetSpecialSystemDirectory(Mac_DefaultDownloadDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_DesktopDirectory) {
    rv = GetSpecialSystemDirectory(Mac_UserDesktopDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_DocumentsDirectory) {
    rv = GetSpecialSystemDirectory(Mac_UserDocumentsDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_LocalApplicationsDirectory) {
    rv = GetSpecialSystemDirectory(Mac_LocalApplicationsDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_UserPreferencesDirectory) {
    rv = GetSpecialSystemDirectory(Mac_UserPreferencesDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_PictureDocumentsDirectory) {
    rv = GetSpecialSystemDirectory(Mac_PictureDocumentsDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_DefaultScreenshotDirectory) {
    rv = GetSpecialSystemDirectory(Mac_DefaultScreenshotDirectory,
                                   getter_AddRefs(localFile));
  }
#elif defined(XP_WIN)
  else if (inAtom == nsGkAtoms::DirectoryService_SystemDirectory) {
    rv = GetSpecialSystemDirectory(Win_SystemDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_WindowsDirectory) {
    rv = GetSpecialSystemDirectory(Win_WindowsDirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_WindowsProgramFiles) {
    rv = GetSpecialSystemDirectory(Win_ProgramFiles, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::Home) {
    rv =
        GetSpecialSystemDirectory(Win_HomeDirectory, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_Programs) {
    rv = GetSpecialSystemDirectory(Win_Programs, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_Favorites) {
    rv = GetSpecialSystemDirectory(Win_Favorites, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_DesktopDirectory) {
    rv = GetSpecialSystemDirectory(Win_Desktopdirectory,
                                   getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_DocumentsDirectory) {
    rv = GetSpecialSystemDirectory(Win_Documents, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_Appdata) {
    rv = GetSpecialSystemDirectory(Win_Appdata, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_LocalAppdata) {
    rv = GetSpecialSystemDirectory(Win_LocalAppdata, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_WinCookiesDirectory) {
    rv = GetSpecialSystemDirectory(Win_Cookies, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_DefaultDownloadDirectory) {
    rv = GetSpecialSystemDirectory(Win_Downloads, getter_AddRefs(localFile));
  } else if (inAtom == nsGkAtoms::DirectoryService_OneDrivePersonalDirectory) {
    // OneDrives can be added, removed or even moved at any time.
    *aPersistent = false;
    rv = GetSpecialSystemDirectory(Win_OneDrivePersonal,
                                   getter_AddRefs(localFile));
  }
#elif defined(XP_UNIX)
#ifdef MOZ_FIREBLOOD_GECKO
  else if (fb_xpcom_dir4_is_home(inAtom == nsGkAtoms::Home ? 1u : 0u) != 0u) {
#else
  else if (inAtom == nsGkAtoms::Home) {
#endif
    rv = GetSpecialSystemDirectory(Unix_HomeDirectory,
                                   getter_AddRefs(localFile));
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_xpcom_dir4_is_desktop(
                 inAtom == nsGkAtoms::DirectoryService_OS_DesktopDirectory
                     ? 1u
                     : 0u) != 0u) {
#else
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_DesktopDirectory) {
#endif
    rv = GetSpecialSystemDirectory(Unix_XDG_Desktop, getter_AddRefs(localFile));
    *aPersistent = false;
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_xpcom_dir4_is_download(
                 inAtom == nsGkAtoms::DirectoryService_DefaultDownloadDirectory
                     ? 1u
                     : 0u) != 0u) {
#else
  } else if (inAtom == nsGkAtoms::DirectoryService_DefaultDownloadDirectory) {
#endif
    rv =
        GetSpecialSystemDirectory(Unix_XDG_Download, getter_AddRefs(localFile));
    *aPersistent = false;
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_xpcom_dir4_is_sys_cfg(
                 inAtom == nsGkAtoms::DirectoryService_OS_SystemConfigDir
                     ? 1u
                     : 0u) != 0u) {
#else
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_SystemConfigDir) {
#endif
    rv = GetSpecialSystemDirectory(Unix_SystemConfigDirectory,
                                   getter_AddRefs(localFile));
#ifdef MOZ_FIREBLOOD_GECKO
  } else if (fb_xpcom_dir4_is_docs(
                 inAtom == nsGkAtoms::DirectoryService_OS_DocumentsDirectory
                     ? 1u
                     : 0u) != 0u) {
#else
  } else if (inAtom == nsGkAtoms::DirectoryService_OS_DocumentsDirectory) {
#endif
    rv = GetSpecialSystemDirectory(Unix_XDG_Documents,
                                   getter_AddRefs(localFile));
  }
#endif

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_get_file_failed(static_cast<uint32_t>(rv)) != 0u) {
#else
  if (NS_FAILED(rv)) {
#endif
    return rv;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_dir4_has_local_file(localFile ? 1u : 0u) == 0u) {
#else
  if (!localFile) {
#endif
    return NS_ERROR_FAILURE;
  }

  localFile.forget(aResult);
  return NS_OK;
}

NS_IMETHODIMP
nsDirectoryService::GetFiles(const char* aProp, nsISimpleEnumerator** aResult) {
  NS_ENSURE_ARG(aProp);
  NS_ENSURE_ARG(aResult);
  *aResult = nullptr;

#ifdef XP_WIN
  if (!strcmp(aProp, NS_WIN_ONEDRIVE_BUSINESS_DIR_LIST)) {
    nsCOMArray<nsIFile> directories;
    nsresult rv =
        GetSpecialSystemDirectoryList(Win_OneDriveBusiness, directories);
    NS_ENSURE_SUCCESS(rv, rv);
    rv = NS_NewArrayEnumerator(aResult, directories, NS_GET_IID(nsIFile));
    NS_ENSURE_SUCCESS(rv, rv);
    return NS_SUCCESS_AGGREGATE_RESULT;
  }
#endif  // XP_WIN
  return NS_ERROR_FAILURE;
}

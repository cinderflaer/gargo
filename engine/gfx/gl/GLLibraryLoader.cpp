/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "GLLibraryLoader.h"

#include <regex>

#include "mozilla/gfx/Logging.h"
#include "nsDebug.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

#ifdef WIN32
#  include <windows.h>
#endif

namespace mozilla {
namespace gl {

void ClearSymbols(const SymLoadStruct* const firstStruct) {
  for (auto itr = firstStruct; itr->symPointer; ++itr) {
    *itr->symPointer = nullptr;
  }
}

bool SymbolLoader::LoadSymbols(const SymLoadStruct* const firstStruct,
                               const bool warnOnFailures) const {
  bool ok = true;

  for (auto itr = firstStruct; itr->symPointer; ++itr) {
    *itr->symPointer = nullptr;

#ifdef MOZ_FIREBLOOD_GECKO
    for (const auto& s : itr->symNames) {
      if (!fb_gfx_glll_has_sym_name(s ? 1 : 0)) break;

      const auto p = GetProcAddress(s);
      if (fb_gfx_glll_found_proc(p ? 1 : 0)) {
        *itr->symPointer = p;
        break;
      }
    }

    if (fb_gfx_glll_should_warn_missing(*itr->symPointer ? 1 : 0,
                                        warnOnFailures ? 1 : 0)) {
      printf_stderr("Can't find symbol '%s'.\n", itr->symNames[0]);
      ok = false;
    } else if (!*itr->symPointer) {
      ok = false;
    }
#else
    for (const auto& s : itr->symNames) {
      if (!s) break;

      const auto p = GetProcAddress(s);
      if (p) {
        *itr->symPointer = p;
        break;
      }
    }

    if (!*itr->symPointer) {
      if (warnOnFailures) {
        printf_stderr("Can't find symbol '%s'.\n", itr->symNames[0]);
      }
      ok = false;
    }
#endif
  }

  return ok;
}

// -

PRFuncPtr SymbolLoader::GetProcAddress(const char* const name) const {
#ifdef DEBUG
  static const std::regex kRESymbol("[a-z].*");
  if (!std::regex_match(name, kRESymbol)) {
    gfxCriticalError() << "Bad symbol name : " << name;
  }
#endif

  PRFuncPtr ret = nullptr;
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_glll_need_lib_lookup(ret ? 1 : 0, mLib ? 1 : 0)) {
    ret = PR_FindFunctionSymbol(mLib, name);
  }
  if (fb_gfx_glll_need_pfn_lookup(ret ? 1 : 0, mPfn ? 1 : 0)) {
    ret = mPfn(name);
  }
#else
  if (!ret && mLib) {
    ret = PR_FindFunctionSymbol(mLib, name);
  }
  if (!ret && mPfn) {
    ret = mPfn(name);
  }
#endif
  return ret;
}

}  // namespace gl
}  // namespace mozilla

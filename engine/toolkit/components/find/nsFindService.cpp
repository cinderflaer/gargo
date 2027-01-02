/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

/*
 * The sole purpose of the Find service is to store globally the
 * last used Find settings
 *
 */

#include "nsFindService.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

nsFindService::nsFindService()
#ifdef MOZ_FIREBLOOD_GECKO
    : mFindBackwards(fb_media_fns_default_backwards() != 0),
      mWrapFind(fb_media_fns_default_wrap() != 0),
      mEntireWord(fb_media_fns_default_entire_word() != 0),
      mMatchCase(fb_media_fns_default_match_case() != 0) {}
#else
    : mFindBackwards(false),
      mWrapFind(true),
      mEntireWord(false),
      mMatchCase(false) {}
#endif

nsFindService::~nsFindService() = default;

NS_IMPL_ISUPPORTS(nsFindService, nsIFindService)

NS_IMETHODIMP nsFindService::GetSearchString(nsAString& aSearchString) {
  aSearchString = mSearchString;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::SetSearchString(const nsAString& aSearchString) {
  mSearchString = aSearchString;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::GetReplaceString(nsAString& aReplaceString) {
  aReplaceString = mReplaceString;
  return NS_OK;
}
NS_IMETHODIMP nsFindService::SetReplaceString(const nsAString& aReplaceString) {
  mReplaceString = aReplaceString;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::GetFindBackwards(bool* aFindBackwards) {
#ifdef MOZ_FIREBLOOD_GECKO
  NS_ENSURE_ARG_POINTER(fb_media_fns_has_out_ptr(aFindBackwards != nullptr)
                            ? aFindBackwards
                            : nullptr);
  *aFindBackwards = fb_media_fns_bool_val(mFindBackwards) != 0;
#else
  NS_ENSURE_ARG_POINTER(aFindBackwards);
  *aFindBackwards = mFindBackwards;
#endif
  return NS_OK;
}
NS_IMETHODIMP nsFindService::SetFindBackwards(bool aFindBackwards) {
  mFindBackwards = aFindBackwards;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::GetWrapFind(bool* aWrapFind) {
  NS_ENSURE_ARG_POINTER(aWrapFind);
  *aWrapFind = mWrapFind;
  return NS_OK;
}
NS_IMETHODIMP nsFindService::SetWrapFind(bool aWrapFind) {
  mWrapFind = aWrapFind;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::GetEntireWord(bool* aEntireWord) {
  NS_ENSURE_ARG_POINTER(aEntireWord);
  *aEntireWord = mEntireWord;
  return NS_OK;
}
NS_IMETHODIMP nsFindService::SetEntireWord(bool aEntireWord) {
  mEntireWord = aEntireWord;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::GetMatchCase(bool* aMatchCase) {
  NS_ENSURE_ARG_POINTER(aMatchCase);
  *aMatchCase = mMatchCase;
  return NS_OK;
}
NS_IMETHODIMP nsFindService::SetMatchCase(bool aMatchCase) {
  mMatchCase = aMatchCase;
  return NS_OK;
}

NS_IMETHODIMP nsFindService::GetMatchDiacritics(bool* aMatchDiacritics) {
  NS_ENSURE_ARG_POINTER(aMatchDiacritics);
  *aMatchDiacritics = mMatchDiacritics;
  return NS_OK;
}
NS_IMETHODIMP nsFindService::SetMatchDiacritics(bool aMatchDiacritics) {
  mMatchDiacritics = aMatchDiacritics;
  return NS_OK;
}

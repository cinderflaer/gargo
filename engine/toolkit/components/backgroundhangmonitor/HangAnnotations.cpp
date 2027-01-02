/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/HangAnnotations.h"

#include "MainThreadUtils.h"
#include "mozilla/DebugOnly.h"
#include "nsXULAppAPI.h"
#include "mozilla/BackgroundHangMonitor.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {

void BackgroundHangAnnotations::AddAnnotation(const nsString& aName,
                                              const int32_t aData) {
  nsAutoString dataString;
  dataString.AppendInt(aData);
  AppendElement(HangAnnotation(aName, dataString));
}

void BackgroundHangAnnotations::AddAnnotation(const nsString& aName,
                                              const double aData) {
  nsAutoString dataString;
  dataString.AppendFloat(aData);
  AppendElement(HangAnnotation(aName, dataString));
}

void BackgroundHangAnnotations::AddAnnotation(const nsString& aName,
                                              const nsString& aData) {
  AppendElement(HangAnnotation(aName, aData));
}

void BackgroundHangAnnotations::AddAnnotation(const nsString& aName,
                                              const nsCString& aData) {
  NS_ConvertUTF8toUTF16 dataString(aData);
  AppendElement(HangAnnotation(aName, dataString));
}

void BackgroundHangAnnotations::AddAnnotation(const nsString& aName,
                                              const bool aData) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_han_bool_flag(aData)) {
#else
  if (aData) {
#endif
    AppendElement(HangAnnotation(aName, u"true"_ns));
  } else {
    AppendElement(HangAnnotation(aName, u"false"_ns));
  }
}

BackgroundHangAnnotators::BackgroundHangAnnotators()
    : mMutex("BackgroundHangAnnotators::mMutex") {
  MOZ_COUNT_CTOR(BackgroundHangAnnotators);
}

BackgroundHangAnnotators::~BackgroundHangAnnotators() {
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_han_is_empty(mAnnotators.empty()));
#else
  MOZ_ASSERT(mAnnotators.empty());
#endif
  MOZ_COUNT_DTOR(BackgroundHangAnnotators);
}

bool BackgroundHangAnnotators::Register(BackgroundHangAnnotator& aAnnotator) {
  MutexAutoLock lock(mMutex);
  auto result = mAnnotators.insert(&aAnnotator);
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_han_inserted(result.second) != 0;
#else
  return result.second;
#endif
}

bool BackgroundHangAnnotators::Unregister(BackgroundHangAnnotator& aAnnotator) {
  MutexAutoLock lock(mMutex);
  DebugOnly<std::set<BackgroundHangAnnotator*>::size_type> numErased;
  numErased = mAnnotators.erase(&aAnnotator);
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_han_erased_one(static_cast<uint64_t>(numErased == 1)));
  return !fb_media_han_has_annotators(mAnnotators.empty());
#else
  MOZ_ASSERT(numErased == 1);
  return mAnnotators.empty();
#endif
}

BackgroundHangAnnotations BackgroundHangAnnotators::GatherAnnotations() {
  BackgroundHangAnnotations annotations;
  {  // Scope for lock
    MutexAutoLock lock(mMutex);
    for (auto mAnnotator : mAnnotators) {
      mAnnotator->AnnotateHang(annotations);
    }
  }
  return annotations;
}

}  // namespace mozilla

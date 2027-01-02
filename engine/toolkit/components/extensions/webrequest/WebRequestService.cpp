/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "WebRequestService.h"

#include "mozilla/Assertions.h"
#include "mozilla/ClearOnShutdown.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;
using namespace mozilla::dom;
using namespace mozilla::extensions;

static StaticRefPtr<WebRequestService> sWebRequestService;

/* static */ WebRequestService& WebRequestService::GetSingleton() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_wrs_has_singleton(sWebRequestService != nullptr ? 1 : 0) == 0) {
    sWebRequestService = new WebRequestService();
    ClearOnShutdown(&sWebRequestService);
  }
#else
  if (!sWebRequestService) {
    sWebRequestService = new WebRequestService();
    ClearOnShutdown(&sWebRequestService);
  }
#endif
  return *sWebRequestService;
}

UniquePtr<WebRequestChannelEntry> WebRequestService::RegisterChannel(
    ChannelWrapper* aChannel) {
  UniquePtr<ChannelEntry> entry(new ChannelEntry(aChannel));
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_DIAGNOSTIC_ASSERT(
      fb_media_wrs_valid_channel_id(entry->mChannelId) != 0);
#endif

  mChannelEntries.WithEntryHandle(entry->mChannelId, [&](auto&& key) {
#ifdef MOZ_FIREBLOOD_GECKO
    MOZ_DIAGNOSTIC_ASSERT(fb_media_wrs_entry_empty(key ? 1 : 0) != 0);
#else
    MOZ_DIAGNOSTIC_ASSERT(!key);
#endif
    key.Insert(entry.get());
  });

  return entry;
}

already_AddRefed<nsITraceableChannel> WebRequestService::GetTraceableChannel(
    uint64_t aChannelId, const WebExtensionPolicy& aAddon,
    ContentParent* aContentParent) {
  if (auto entry = mChannelEntries.Get(aChannelId)) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_wrs_has_entry(entry != nullptr ? 1 : 0) != 0 &&
        fb_media_wrs_has_channel(entry->mChannel != nullptr ? 1 : 0) != 0) {
      return entry->mChannel->GetTraceableChannel(aAddon, aContentParent);
    }
#else
    if (entry->mChannel) {
      return entry->mChannel->GetTraceableChannel(aAddon, aContentParent);
    }
#endif
  }
  return nullptr;
}

WebRequestChannelEntry::WebRequestChannelEntry(ChannelWrapper* aChannel)
    : mChannelId(aChannel->Id()), mChannel(aChannel) {}

WebRequestChannelEntry::~WebRequestChannelEntry() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_wrs_has_singleton(sWebRequestService != nullptr ? 1 : 0) != 0) {
    sWebRequestService->mChannelEntries.Remove(mChannelId);
  }
#else
  if (sWebRequestService) {
    sWebRequestService->mChannelEntries.Remove(mChannelId);
  }
#endif
}

/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this file,
 * You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/extensions/ExtensionsChild.h"
#include "mozilla/extensions/ExtensionsParent.h"

#include "mozilla/ClearOnShutdown.h"
#include "mozilla/dom/ContentChild.h"
#include "mozilla/dom/InProcessChild.h"
#include "mozilla/dom/InProcessParent.h"
#include "mozilla/ipc/Endpoint.h"
#include "nsXULAppAPI.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla::dom;

namespace mozilla {
namespace extensions {

NS_IMPL_ISUPPORTS(ExtensionsChild, nsIObserver)

/* static */
ExtensionsChild& ExtensionsChild::Get() {
  static RefPtr<ExtensionsChild> sInstance;

#ifdef MOZ_FIREBLOOD_GECKO
  if (MOZ_UNLIKELY(fb_media_extc_no_instance(sInstance ? 1 : 0) != 0)) {
#else
  if (MOZ_UNLIKELY(!sInstance)) {
#endif
    sInstance = new ExtensionsChild();
    sInstance->Init();
    ClearOnShutdown(&sInstance);
  }
  return *sInstance;
}

/* static */
already_AddRefed<ExtensionsChild> ExtensionsChild::GetSingleton() {
  return do_AddRef(&Get());
}

void ExtensionsChild::Init() {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_extc_is_content(XRE_IsContentProcess() ? 1 : 0) != 0) {
    ContentChild::GetSingleton()->SendPExtensionsConstructor(this);
  } else {
    InProcessChild* ipChild = InProcessChild::Singleton();
    InProcessParent* ipParent = InProcessParent::Singleton();
    if (fb_media_extc_missing_inproc(ipChild ? 1 : 0, ipParent ? 1 : 0) != 0) {
      return;
    }
    MOZ_ASSERT(fb_media_extc_has_both_inproc(ipChild ? 1 : 0,
                                             ipParent ? 1 : 0) != 0);
#else
  if (XRE_IsContentProcess()) {
    ContentChild::GetSingleton()->SendPExtensionsConstructor(this);
  } else {
    InProcessChild* ipChild = InProcessChild::Singleton();
    InProcessParent* ipParent = InProcessParent::Singleton();
    if (!ipChild || !ipParent) {
      return;
    }
#endif

    RefPtr parent = new ExtensionsParent();

    ManagedEndpoint<PExtensionsParent> endpoint =
        ipChild->OpenPExtensionsEndpoint(this);
    (void)ipParent->BindPExtensionsEndpoint(std::move(endpoint), parent);
  }
}

void ExtensionsChild::ActorDestroy(ActorDestroyReason aWhy) {}

/* nsIObserver */

NS_IMETHODIMP ExtensionsChild::Observe(nsISupports*, const char* aTopic,
                                       const char16_t*) {
  // Since this class is created at startup by the Category Manager, it's
  // expected to implement nsIObserver; however, we have nothing interesting
  // to do here.
#ifdef MOZ_FIREBLOOD_GECKO
  MOZ_ASSERT(fb_media_extc_is_startup(strcmp(aTopic, "app-startup")) != 0);
#else
  MOZ_ASSERT(strcmp(aTopic, "app-startup") == 0);
#endif

  return NS_OK;
}

}  // namespace extensions
}  // namespace mozilla

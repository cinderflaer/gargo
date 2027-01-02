/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "ShutdownTracker.h"

#include "mozilla/Services.h"
#include "nsCOMPtr.h"
#include "nsIObserver.h"
#include "nsIObserverService.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace image {

class ShutdownTrackerImpl;

///////////////////////////////////////////////////////////////////////////////
// Static Data
///////////////////////////////////////////////////////////////////////////////

// Whether we've observed shutdown starting yet.
static bool sShutdownHasStarted = false;

///////////////////////////////////////////////////////////////////////////////
// Implementation
///////////////////////////////////////////////////////////////////////////////

struct ShutdownObserver : public nsIObserver {
  NS_DECL_ISUPPORTS

  NS_IMETHOD Observe(nsISupports*, const char* aTopic,
                     const char16_t*) override {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_gfx_sdtr_not_shutdown_topic(strcmp(aTopic, "xpcom-will-shutdown"))) {
      return NS_OK;
    }

    nsCOMPtr<nsIObserverService> os = services::GetObserverService();
    if (fb_gfx_sdtr_has_observer_service(os ? 1 : 0)) {
      os->RemoveObserver(this, "xpcom-will-shutdown");
    }
#else
    if (strcmp(aTopic, "xpcom-will-shutdown") != 0) {
      return NS_OK;
    }

    nsCOMPtr<nsIObserverService> os = services::GetObserverService();
    if (os) {
      os->RemoveObserver(this, "xpcom-will-shutdown");
    }
#endif

    sShutdownHasStarted = true;
    return NS_OK;
  }

 private:
  virtual ~ShutdownObserver() = default;
};

NS_IMPL_ISUPPORTS(ShutdownObserver, nsIObserver)

///////////////////////////////////////////////////////////////////////////////
// Public API
///////////////////////////////////////////////////////////////////////////////

/* static */
void ShutdownTracker::Initialize() {
  nsCOMPtr<nsIObserverService> os = services::GetObserverService();
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_gfx_sdtr_has_observer_service(os ? 1 : 0)) {
#else
  if (os) {
#endif
    os->AddObserver(new ShutdownObserver, "xpcom-will-shutdown", false);
  }
}

/* static */
bool ShutdownTracker::ShutdownHasStarted() { return sShutdownHasStarted; }

}  // namespace image
}  // namespace mozilla

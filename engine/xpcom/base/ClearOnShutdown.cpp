/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "mozilla/ClearOnShutdown.h"

#include "mozilla/ProfilerMarkers.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla {
namespace ClearOnShutdown_Internal {

// The recorded path is absolute, only the leaf is useful in a marker.
static const char* LeafName(const char* aPath) {
  const char* leaf = aPath;
  for (const char* c = aPath; *c; ++c) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_cos_is_path_sep(static_cast<uint8_t>(*c)) != 0u) {
#else
    if (*c == '/' || *c == '\\') {
#endif
      leaf = c + 1;
    }
  }
  return leaf;
}

Array<StaticAutoPtr<ShutdownList>,
      static_cast<size_t>(ShutdownPhase::ShutdownPhase_Length)>
    sShutdownObservers;
ShutdownPhase sCurrentClearOnShutdownPhase = ShutdownPhase::NotInShutdown;

void InsertIntoShutdownList(ShutdownObserver* aObserver, ShutdownPhase aPhase) {
  // Adding a ClearOnShutdown for a "past" phase is an error.
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cos_is_past_phase(PastShutdownPhase(aPhase) ? 1u : 0u) != 0u) {
#else
  if (PastShutdownPhase(aPhase)) {
#endif
    MOZ_ASSERT(false, "ClearOnShutdown for phase that already was cleared");
    aObserver->Shutdown();
    delete aObserver;
    return;
  }

#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_cos_missing_list(
          sShutdownObservers[static_cast<size_t>(aPhase)] ? 1u : 0u) != 0u) {
#else
  if (!(sShutdownObservers[static_cast<size_t>(aPhase)])) {
#endif
    sShutdownObservers[static_cast<size_t>(aPhase)] = new ShutdownList();
  }
  sShutdownObservers[static_cast<size_t>(aPhase)]->insertBack(aObserver);
}

}  // namespace ClearOnShutdown_Internal

// Called by AdvanceShutdownPhase each time we switch a phase. Will null out
// pointers added by ClearOnShutdown for all phases up to and including aPhase.
void KillClearOnShutdown(ShutdownPhase aPhase) {
  using namespace ClearOnShutdown_Internal;

  MOZ_ASSERT(NS_IsMainThread());
  // Shutdown only goes one direction...
  MOZ_ASSERT(!PastShutdownPhase(aPhase));

  // Set the phase before notifying observers to make sure that they can't run
  // any code which isn't allowed to run after the start of this phase.
  sCurrentClearOnShutdownPhase = aPhase;

  // It's impossible to add an entry for a "past" phase; this is blocked in
  // ClearOnShutdown, but clear them out anyways in case there are phases
  // that weren't passed to KillClearOnShutdown.
#ifdef MOZ_FIREBLOOD_GECKO
  for (size_t phase = static_cast<size_t>(ShutdownPhase::First);
       fb_xpcom_cos_phase_in_range(static_cast<uint64_t>(phase),
                                   static_cast<uint64_t>(aPhase)) != 0u;
       phase = static_cast<size_t>(fb_xpcom_cos_next_phase(static_cast<uint64_t>(phase)))) {
    if (fb_xpcom_cos_has_phase_list(
            sShutdownObservers[static_cast<size_t>(phase)] ? 1u : 0u) != 0u) {
#else
  for (size_t phase = static_cast<size_t>(ShutdownPhase::First);
       phase <= static_cast<size_t>(aPhase); phase++) {
    if (sShutdownObservers[static_cast<size_t>(phase)]) {
#endif
      while (ShutdownObserver* observer =
                 sShutdownObservers[static_cast<size_t>(phase)]->popLast()) {
        AUTO_PROFILER_MARKER_FMT("ClearOnShutdownEntry", OTHER, {},
                                 "{} ({}:{})",
                                 observer->mLocation.function_name(),
                                 LeafName(observer->mLocation.file_name()),
                                 observer->mLocation.line());
        observer->Shutdown();
        delete observer;
      }
      sShutdownObservers[static_cast<size_t>(phase)] = nullptr;
    }
  }
}

}  // namespace mozilla

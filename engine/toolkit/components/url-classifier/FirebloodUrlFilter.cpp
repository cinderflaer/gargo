/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodUrlFilter.h"

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "mozilla/Atomics.h"
#include "mozilla/ClearOnShutdown.h"
#include "mozilla/StaticMutex.h"
#include "mozilla/StaticPtr.h"
#include "nsString.h"
#include "nsThreadUtils.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

namespace mozilla::net {

namespace {

constexpr uint64_t kShieldMaxRules = 524288;
constexpr size_t kShieldLineBufSize = 4096;
constexpr size_t kShieldMaxRuleLen = 2048;

StaticMutex sGlobalLock;
StaticAutoPtr<FirebloodUrlFilter> sGlobal;
Atomic<bool, Relaxed> sGlobalActive{false};
Atomic<bool, ReleaseAcquire> sGlobalInitialized{false};
bool sGlobalShutDown = false;
bool sShutdownRegistered = false;

void ShutdownGlobal() {
  StaticMutexAutoLock lock(sGlobalLock);
  sGlobalActive = false;
  sGlobalShutDown = true;
  sGlobalInitialized = true;
  sGlobal = nullptr;
}

void RegisterShutdownOnMainThread() {
  if (NS_IsMainThread()) {
    RunOnShutdown(&ShutdownGlobal);
    return;
  }
  NS_DispatchToMainThread(
      NS_NewRunnableFunction("FirebloodUrlFilterShutdown",
                             []() { RunOnShutdown(&ShutdownGlobal); }));
}

bool ResolveRulesPath(char* aBuf, size_t aBufLen) {
  if (!aBuf || aBufLen == 0) {
    return false;
  }
  const char* envPath = std::getenv("FIREBLOOD_SHIELD_RULES");
  if (envPath && envPath[0] != '\0') {
    int n = std::snprintf(aBuf, aBufLen, "%s", envPath);
    return n > 0 && static_cast<size_t>(n) < aBufLen;
  }
  const char* home = std::getenv("HOME");
  if (home && home[0] != '\0') {
    int n = std::snprintf(aBuf, aBufLen, "%s/.fireblood/shield/engine-rules.txt",
                          home);
    return n > 0 && static_cast<size_t>(n) < aBufLen;
  }
  return false;
}

bool ParseRuleLine(FILE* aFp, char* aLine, size_t aLineCap, char* aOutOp,
                   const char** aOutPayload, size_t* aOutLen) {
  size_t len = std::strlen(aLine);
  // Discard remainder of overlong lines so a pattern is never split.
  if (len == aLineCap - 1 && aLine[len - 1] != '\n') {
    int ch = 0;
    while ((ch = std::fgetc(aFp)) != EOF && ch != '\n') {
    }
    return false;
  }

  while (len > 0 && (aLine[len - 1] == '\n' || aLine[len - 1] == '\r' ||
                     aLine[len - 1] == ' ' || aLine[len - 1] == '\t')) {
    aLine[--len] = '\0';
  }
  if (len < 3 || aLine[0] == '#') {
    return false;
  }
  if (aLine[1] != ' ' && aLine[1] != '\t') {
    return false;
  }
  const char* payload = aLine + 2;
  while (*payload == ' ' || *payload == '\t') {
    ++payload;
  }
  const size_t payloadLen = std::strlen(payload);
  if (payloadLen == 0 || payloadLen > kShieldMaxRuleLen) {
    return false;
  }
  *aOutOp = aLine[0];
  *aOutPayload = payload;
  *aOutLen = payloadLen;
  return true;
}

bool IsCapacityError(int32_t aRc) {
#ifdef MOZ_FIREBLOOD_GECKO
  return fb_media_uc_is_cap_err(aRc, FB_ERR_FULL, FB_ERR_NOMEM) != 0;
#else
  return aRc == FB_ERR_FULL || aRc == FB_ERR_NOMEM;
#endif
}

bool LoadRulesFile(FirebloodUrlFilter* aFilter, const char* aPath) {
  if (!aFilter || !aPath) {
    return false;
  }
  FILE* fp = std::fopen(aPath, "r");
  if (!fp) {
    return false;
  }
  if (!aFilter->Open(kShieldMaxRules)) {
    std::fclose(fp);
    return false;
  }

  char line[kShieldLineBufSize];
  bool allowDomainsFull = false;
  bool allowPatternsFull = false;

  // Pass 1: load allow/unbreak rules first so they are never dropped on cap.
  while (std::fgets(line, static_cast<int>(sizeof(line)), fp)) {
    char op = 0;
    const char* payload = nullptr;
    size_t payloadLen = 0;
    if (!ParseRuleLine(fp, line, sizeof(line), &op, &payload, &payloadLen)) {
      continue;
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(payload);
    if (op == 'A' && !allowDomainsFull) {
      if (IsCapacityError(aFilter->AddDomain(bytes, payloadLen, FB_RES_ALL,
                                             FB_FILTER_RULE_ALLOW))) {
        allowDomainsFull = true;
      }
    } else if (op == 'Q' && !allowPatternsFull) {
      if (IsCapacityError(aFilter->AddPattern(bytes, payloadLen, FB_RES_ALL,
                                              FB_FILTER_RULE_ALLOW))) {
        allowPatternsFull = true;
      }
    }
    if (allowDomainsFull && allowPatternsFull) {
      break;
    }
  }

  // Pass 2: load block rules; stop adding a rule class once capacity is hit.
  if (std::fseek(fp, 0, SEEK_SET) == 0) {
    bool blockDomainsFull = false;
    bool blockPatternsFull = false;
    while (std::fgets(line, static_cast<int>(sizeof(line)), fp)) {
      char op = 0;
      const char* payload = nullptr;
      size_t payloadLen = 0;
      if (!ParseRuleLine(fp, line, sizeof(line), &op, &payload, &payloadLen)) {
        continue;
      }
      const auto* bytes = reinterpret_cast<const uint8_t*>(payload);
      if ((op == 'B' || op == 'T') && !blockDomainsFull) {
        const uint32_t flags =
            op == 'T' ? FB_FILTER_RULE_THIRD_PARTY_ONLY : 0u;
        if (IsCapacityError(
                aFilter->AddDomain(bytes, payloadLen, FB_RES_ALL, flags))) {
          blockDomainsFull = true;
        }
      } else if (op == 'P' && !blockPatternsFull) {
        if (IsCapacityError(
                aFilter->AddPattern(bytes, payloadLen, FB_RES_ALL, 0u))) {
          blockPatternsFull = true;
        }
      }
      if (blockDomainsFull && blockPatternsFull) {
        break;
      }
    }
  }

  std::fclose(fp);
  return true;
}

}  // namespace

/* static */
bool FirebloodUrlFilter::HasRules() {
  if (sGlobalInitialized) {
    return sGlobalActive;
  }
  bool active = false;
  bool needRegisterShutdown = false;
  {
    StaticMutexAutoLock lock(sGlobalLock);
    if (sGlobalShutDown) {
      return false;
    }
    if (!sGlobalInitialized) {
      char pathBuf[1024];
      if (ResolveRulesPath(pathBuf, sizeof(pathBuf))) {
        auto filter = new FirebloodUrlFilter();
        if (LoadRulesFile(filter, pathBuf)) {
          sGlobal = filter;
          active = true;
          if (!sShutdownRegistered) {
            sShutdownRegistered = true;
            needRegisterShutdown = true;
          }
        } else {
          delete filter;
        }
      }
      sGlobalActive = active;
      sGlobalInitialized = true;
    } else {
      active = sGlobalActive;
    }
  }
  // Register outside sGlobalLock: RunOnShutdown invokes synchronously if the
  // shutdown phase has already started.
  if (needRegisterShutdown) {
    RegisterShutdownOnMainThread();
  }
  return active;
}

/* static */
int32_t FirebloodUrlFilter::CheckRequest(const nsACString& aHost,
                                         const nsACString& aSpec,
                                         uint32_t aResMask, bool aThirdParty,
                                         bool aIsHttps) {
  if (!HasRules()) {
    return FB_FILTER_NONE;
  }
  int32_t result = FB_FILTER_NONE;

  {
    StaticMutexAutoLock lock(sGlobalLock);
    if (sGlobalShutDown) {
      return FB_FILTER_NONE;
    }
    FirebloodUrlFilter* filter = sGlobal.get();
    if (filter && filter->IsOpen()) {
      uint32_t reqFlags = 0;
      if (aThirdParty) {
        reqFlags |= FB_FILTER_REQ_THIRD_PARTY;
      }
      if (aIsHttps) {
        reqFlags |= FB_FILTER_REQ_HTTPS;
      }
      result =
          filter->Match(reinterpret_cast<const uint8_t*>(aHost.BeginReading()),
                        aHost.Length(),
                        reinterpret_cast<const uint8_t*>(aSpec.BeginReading()),
                        aSpec.Length(), aResMask, reqFlags);
    }
  }

  return result;
}

FirebloodUrlFilter::~FirebloodUrlFilter() { (void)Close(); }

bool FirebloodUrlFilter::Open(uint64_t aMaxRules) {
  (void)Close();
  mHandle = fb_filter_open(aMaxRules);
  return mHandle != 0;
}

int32_t FirebloodUrlFilter::Close() {
  if (mHandle == 0) {
    return FB_OK;
  }
  int32_t rc = fb_filter_close(mHandle);
  if (rc == FB_OK) {
    mHandle = 0;
  }
  return rc;
}

int32_t FirebloodUrlFilter::AddDomain(const uint8_t* aDomain, size_t aDomainLen,
                                      uint32_t aResourceMask,
                                      uint32_t aRuleFlags) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_add_domain(mHandle, aDomain, aDomainLen, aResourceMask,
                              aRuleFlags);
}

int32_t FirebloodUrlFilter::AddPattern(const uint8_t* aPat, size_t aPatLen,
                                       uint32_t aResourceMask,
                                       uint32_t aRuleFlags) {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_add_pattern(mHandle, aPat, aPatLen, aResourceMask,
                               aRuleFlags);
}

int32_t FirebloodUrlFilter::Match(const uint8_t* aHost, size_t aHostLen,
                                  const uint8_t* aUrl, size_t aUrlLen,
                                  uint32_t aResourceType,
                                  uint32_t aReqFlags) const {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_match(mHandle, aHost, aHostLen, aUrl, aUrlLen, aResourceType,
                         aReqFlags);
}

int32_t FirebloodUrlFilter::Clear() {
  if (mHandle == 0) {
    return FB_ERR_INVALID;
  }
  return fb_filter_clear(mHandle);
}

bool FirebloodUrlFilter::GetStats(FbFilterStats* aOut) const {
  return mHandle != 0 && aOut != nullptr &&
         fb_filter_stats(mHandle, aOut) == FB_OK;
}

}  // namespace mozilla::net

#endif  // MOZ_FIREBLOOD_GECKO

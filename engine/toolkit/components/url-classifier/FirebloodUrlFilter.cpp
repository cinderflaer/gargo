/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "FirebloodUrlFilter.h"

#ifdef MOZ_FIREBLOOD_GECKO

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "mozilla/ClearOnShutdown.h"
#include "mozilla/StaticMutex.h"
#include "mozilla/StaticPtr.h"
#include "nsString.h"
#include "nsThreadUtils.h"

namespace mozilla::net {

namespace {

constexpr uint64_t kShieldMaxRules = 524288;
constexpr size_t kShieldLineBufSize = 4096;
constexpr size_t kShieldMaxRuleLen = 2048;

StaticMutex sGlobalLock;
StaticAutoPtr<FirebloodUrlFilter> sGlobal;
bool sGlobalInitialized = false;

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
  while (std::fgets(line, static_cast<int>(sizeof(line)), fp)) {
    size_t len = std::strlen(line);
    // Discard remainder of overlong lines so a pattern is never split.
    if (len == sizeof(line) - 1 && line[len - 1] != '\n') {
      int ch = 0;
      while ((ch = std::fgetc(fp)) != EOF && ch != '\n') {
      }
      continue;
    }

    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r' ||
                       line[len - 1] == ' ' || line[len - 1] == '\t')) {
      line[--len] = '\0';
    }
    if (len < 3 || line[0] == '#') {
      continue;
    }
    const char op = line[0];
    if (line[1] != ' ' && line[1] != '\t') {
      continue;
    }
    const char* payload = line + 2;
    while (*payload == ' ' || *payload == '\t') {
      ++payload;
    }
    const size_t payloadLen = std::strlen(payload);
    if (payloadLen == 0 || payloadLen > kShieldMaxRuleLen) {
      continue;
    }
    const auto* bytes = reinterpret_cast<const uint8_t*>(payload);
    switch (op) {
      case 'B':
        (void)aFilter->AddDomain(bytes, payloadLen, FB_RES_ALL, 0);
        break;
      case 'T':
        (void)aFilter->AddDomain(bytes, payloadLen, FB_RES_ALL,
                                 FB_FILTER_RULE_THIRD_PARTY_ONLY);
        break;
      case 'A':
        (void)aFilter->AddDomain(bytes, payloadLen, FB_RES_ALL,
                                 FB_FILTER_RULE_ALLOW);
        break;
      case 'P':
        (void)aFilter->AddPattern(bytes, payloadLen, FB_RES_ALL, 0);
        break;
      case 'Q':
        (void)aFilter->AddPattern(bytes, payloadLen, FB_RES_ALL,
                                  FB_FILTER_RULE_ALLOW);
        break;
      default:
        break;
    }
  }

  std::fclose(fp);
  return true;
}

FirebloodUrlFilter* EnsureGlobalLocked() {
  if (!sGlobalInitialized) {
    sGlobalInitialized = true;
    char pathBuf[1024];
    if (ResolveRulesPath(pathBuf, sizeof(pathBuf))) {
      auto filter = new FirebloodUrlFilter();
      if (LoadRulesFile(filter, pathBuf)) {
        sGlobal = filter;
        if (NS_IsMainThread()) {
          ClearOnShutdown(&sGlobal);
        }
      } else {
        delete filter;
      }
    }
  }
  return sGlobal.get();
}

}  // namespace

/* static */
FirebloodUrlFilter* FirebloodUrlFilter::Global() {
  StaticMutexAutoLock lock(sGlobalLock);
  return EnsureGlobalLocked();
}

/* static */
int32_t FirebloodUrlFilter::CheckRequest(const nsACString& aHost,
                                         const nsACString& aSpec,
                                         uint32_t aResMask, bool aThirdParty,
                                         bool aIsHttps) {
  StaticMutexAutoLock lock(sGlobalLock);
  FirebloodUrlFilter* filter = EnsureGlobalLocked();
  if (!filter || !filter->IsOpen()) {
    return FB_FILTER_NONE;
  }
  uint32_t reqFlags = 0;
  if (aThirdParty) {
    reqFlags |= FB_FILTER_REQ_THIRD_PARTY;
  }
  if (aIsHttps) {
    reqFlags |= FB_FILTER_REQ_HTTPS;
  }
  return filter->Match(reinterpret_cast<const uint8_t*>(aHost.BeginReading()),
                       aHost.Length(),
                       reinterpret_cast<const uint8_t*>(aSpec.BeginReading()),
                       aSpec.Length(), aResMask, reqFlags);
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

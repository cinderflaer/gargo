/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsXULAppAPI.h"
#include "nsINIParser.h"
#include "nsIFile.h"
#include "mozilla/XREAppData.h"

// This include must appear early in the unified cpp file for toolkit/xre to
// make sure OSX APIs make use of the OSX TextRange before mozilla::TextRange is
// declared and made a global symbol by a "using namespace mozilla" declaration.
#ifdef XP_MACOSX
#  include <Carbon/Carbon.h>
#endif

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

using namespace mozilla;

static void ReadString(nsINIParser& parser, const char* section,
                       const char* key, XREAppData::CharPtr& result) {
  nsCString str;
  nsresult rv = parser.GetString(section, key, str);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_capd_rv_ok(NS_SUCCEEDED(rv) ? 1 : 0) != 0) {
    result = str.get();
  }
#else
  if (NS_SUCCEEDED(rv)) {
    result = str.get();
  }
#endif
}

struct ReadFlag {
  const char* section;
  const char* key;
  uint32_t flag;
};

static void ReadFlag(nsINIParser& parser, const char* section, const char* key,
                     uint32_t flag, uint32_t& result) {
  char buf[6];  // large enough to hold "false"
  nsresult rv = parser.GetString(section, key, buf, sizeof(buf));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_capd_can_read_flag(
          NS_SUCCEEDED(rv) ? 1 : 0,
          rv == NS_ERROR_LOSS_OF_SIGNIFICANT_DATA ? 1 : 0) != 0) {
    const uint8_t ch = static_cast<uint8_t>(buf[0]);
    if (fb_media_capd_flag_is_true_char(ch) != 0 ||
        fb_media_capd_flag_is_false_char(ch) != 0) {
      result = fb_media_capd_update_flag(result, flag, ch);
    }
  }
#else
  if (NS_SUCCEEDED(rv) || rv == NS_ERROR_LOSS_OF_SIGNIFICANT_DATA) {
    if (buf[0] == '1' || buf[0] == 't' || buf[0] == 'T') {
      result |= flag;
    }
    if (buf[0] == '0' || buf[0] == 'f' || buf[0] == 'F') {
      result &= ~flag;
    }
  }
#endif
}

nsresult XRE_ParseAppData(nsIFile* aINIFile, XREAppData& aAppData) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_capd_has_ini_file(aINIFile != nullptr ? 1 : 0) == 0) {
    return NS_ERROR_INVALID_ARG;
  }
#else
  NS_ENSURE_ARG(aINIFile);
#endif

  nsresult rv;

  nsINIParser parser;
  rv = parser.Init(aINIFile);
  if (NS_FAILED(rv)) return rv;

  ReadString(parser, "App", "Vendor", aAppData.vendor);
  ReadString(parser, "App", "Name", aAppData.name);
  ReadString(parser, "App", "RemotingName", aAppData.remotingName);
  ReadString(parser, "App", "Version", aAppData.version);
  ReadString(parser, "App", "BuildID", aAppData.buildID);
  ReadString(parser, "App", "ID", aAppData.ID);
  ReadString(parser, "App", "Copyright", aAppData.copyright);
  ReadString(parser, "App", "Profile", aAppData.profile);
  ReadString(parser, "Gecko", "MinVersion", aAppData.minVersion);
  ReadString(parser, "Gecko", "MaxVersion", aAppData.maxVersion);
  ReadString(parser, "Crash Reporter", "ServerURL", aAppData.crashReporterURL);
  ReadString(parser, "App", "UAName", aAppData.UAName);
  ReadString(parser, "AppUpdate", "URL", aAppData.updateURL);
  ReadFlag(parser, "XRE", "EnableProfileMigrator",
           NS_XRE_ENABLE_PROFILE_MIGRATOR, aAppData.flags);
  ReadFlag(parser, "Crash Reporter", "Enabled", NS_XRE_ENABLE_CRASH_REPORTER,
           aAppData.flags);

  return NS_OK;
}

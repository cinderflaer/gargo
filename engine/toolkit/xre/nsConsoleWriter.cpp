/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "nsAppRunner.h"

#include "prio.h"
#include "prprf.h"
#include "prenv.h"

#include "nsCRT.h"
#include "nsNativeCharsetUtils.h"
#include "nsString.h"
#include "nsXREDirProvider.h"
#include "nsXULAppAPI.h"

#include "nsIConsoleService.h"
#include "nsIConsoleMessage.h"

#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

void WriteConsoleLog() {
  nsresult rv;

  nsCOMPtr<nsIFile> lfile;

  char* logFileEnv = PR_GetEnv("XRE_CONSOLE_LOG");
#ifdef MOZ_FIREBLOOD_GECKO
  const uint8_t firstEnv = logFileEnv ? static_cast<uint8_t>(*logFileEnv) : 0u;
  if (fb_media_cnwr_has_env_log(logFileEnv != nullptr ? 1 : 0, firstEnv) != 0) {
    rv = XRE_GetFileFromPath(logFileEnv, getter_AddRefs(lfile));
    if (fb_media_cnwr_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) return;
  } else {
    if (fb_media_cnwr_should_log_errors(gLogConsoleErrors ? 1 : 0) == 0) return;

    rv = nsXREDirProvider::GetUserAppDataDirectory(getter_AddRefs(lfile));
    if (fb_media_cnwr_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) return;

    lfile->AppendNative("console.log"_ns);
  }
#else
  if (logFileEnv && *logFileEnv) {
    rv = XRE_GetFileFromPath(logFileEnv, getter_AddRefs(lfile));
    if (NS_FAILED(rv)) return;
  } else {
    if (!gLogConsoleErrors) return;

    rv = nsXREDirProvider::GetUserAppDataDirectory(getter_AddRefs(lfile));
    if (NS_FAILED(rv)) return;

    lfile->AppendNative("console.log"_ns);
  }
#endif

  PRFileDesc* file;
  rv = lfile->OpenNSPRFileDesc(PR_WRONLY | PR_APPEND | PR_CREATE_FILE, 0660,
                               &file);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cnwr_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) return;
#else
  if (NS_FAILED(rv)) return;
#endif

  nsCOMPtr<nsIConsoleService> csrv(do_GetService(NS_CONSOLESERVICE_CONTRACTID));
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cnwr_has_console_svc(csrv != nullptr ? 1 : 0) == 0) {
    PR_Close(file);
    return;
  }
#else
  if (!csrv) {
    PR_Close(file);
    return;
  }
#endif

  nsTArray<RefPtr<nsIConsoleMessage>> messages;

  rv = csrv->GetMessageArray(messages);
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_media_cnwr_rv_failed(NS_FAILED(rv) ? 1 : 0) != 0) {
    PR_Close(file);
    return;
  }

  if (fb_media_cnwr_has_messages(messages.IsEmpty() ? 1 : 0) != 0) {
#else
  if (NS_FAILED(rv)) {
    PR_Close(file);
    return;
  }

  if (!messages.IsEmpty()) {
#endif
    PRExplodedTime etime;
    PR_ExplodeTime(PR_Now(), PR_LocalTimeParameters, &etime);
    char datetime[512];
    PR_FormatTimeUSEnglish(datetime, sizeof(datetime), "%Y-%m-%d %H:%M:%S",
                           &etime);

    PR_fprintf(file, NS_LINEBREAK "*** Console log: %s ***" NS_LINEBREAK,
               datetime);
  }

  nsString msg;
  nsAutoCString nativemsg;

  for (auto& message : messages) {
    rv = message->GetMessageMoz(msg);
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_media_cnwr_msg_ok(NS_SUCCEEDED(rv) ? 1 : 0) != 0) {
      NS_CopyUnicodeToNative(msg, nativemsg);
      PR_fprintf(file, "%s" NS_LINEBREAK, nativemsg.get());
    }
#else
    if (NS_SUCCEEDED(rv)) {
      NS_CopyUnicodeToNative(msg, nativemsg);
      PR_fprintf(file, "%s" NS_LINEBREAK, nativemsg.get());
    }
#endif
  }

  PR_Close(file);
}

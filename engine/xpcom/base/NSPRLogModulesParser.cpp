/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "NSPRLogModulesParser.h"

#include "mozilla/Tokenizer.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko/fireblood_gecko.h"
#endif

const char kDelimiters[] = ", ";
// When changing the characters of a module name, update MODULE_NAME in
// tools/lint/eslint/eslint-plugin-mozilla/lib/rules/valid-log-module.mjs.
const char kAdditionalWordChars[] = "_-.*";

namespace mozilla {

void NSPRLogModulesParser(
    const char* aLogModules,
    const std::function<void(const char*, LogLevel, int32_t)>& aCallback) {
#ifdef MOZ_FIREBLOOD_GECKO
  if (fb_xpcom_nmp_has_input(aLogModules ? 1u : 0u) == 0u) {
#else
  if (!aLogModules) {
#endif
    return;
  }

  Tokenizer parser(aLogModules, kDelimiters, kAdditionalWordChars);
  nsAutoCString moduleName;

  Tokenizer::Token rustModSep =
      parser.AddCustomToken("::", Tokenizer::CASE_SENSITIVE);

  auto readModuleName = [&](nsAutoCString& moduleName) -> bool {
    moduleName.Truncate();
    nsDependentCSubstring sub;
    parser.Record();
    // If the name doesn't include at least one word, we've reached the end.
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_nmp_has_word(parser.ReadWord(sub) ? 1u : 0u) == 0u) {
      return false;
    }
    // We will exit this loop if when any of the condition fails
    while (fb_xpcom_nmp_cont_mod_sep(
               parser.Check(rustModSep) ? 1u : 0u,
               parser.ReadWord(sub) ? 1u : 0u) != 0u) {
    }
#else
    if (!parser.ReadWord(sub)) {
      return false;
    }
    // We will exit this loop if when any of the condition fails
    while (parser.Check(rustModSep) && parser.ReadWord(sub)) {
    }
#endif
    // Claim will include characters of the last sucessfully read item
    parser.Claim(moduleName, Tokenizer::INCLUDE_LAST);
    return true;
  };

  // Format: LOG_MODULES="Foo:2,Bar, Baz:5,rust_crate::mod::file:5"
  while (readModuleName(moduleName)) {
    // Next should be :<level>, default to Error if not provided.
    LogLevel logLevel = LogLevel::Error;
    int32_t levelValue = 0;
#ifdef MOZ_FIREBLOOD_GECKO
    if (fb_xpcom_nmp_has_colon(parser.CheckChar(':') ? 1u : 0u) != 0u) {
      // NB: If a level isn't provided after the ':' we assume the default
      //     Error level is desired. This differs from NSPR which will stop
      //     processing the log module string in this case.
      if (fb_xpcom_nmp_has_int(parser.ReadSignedInteger(&levelValue) ? 1u : 0u) != 0u) {
#else
    if (parser.CheckChar(':')) {
      // NB: If a level isn't provided after the ':' we assume the default
      //     Error level is desired. This differs from NSPR which will stop
      //     processing the log module string in this case.
      if (parser.ReadSignedInteger(&levelValue)) {
#endif
        logLevel = ToLogLevel(levelValue);
      }
    }

    aCallback(moduleName.get(), logLevel, levelValue);

    // Skip ahead to the next token.
    parser.SkipWhites();
  }
}

}  // namespace mozilla

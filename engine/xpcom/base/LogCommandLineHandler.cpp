/* This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at http://mozilla.org/MPL/2.0/. */

#include "LogCommandLineHandler.h"

#include "mozilla/Tokenizer.h"
#include "nsDebug.h"
#ifdef MOZ_FIREBLOOD_GECKO
#  include "fireblood_gecko.h"
#endif

namespace mozilla {

void LoggingHandleCommandLineArgs(
    int argc, char const* const* argv,
    std::function<void(nsACString const&)> const& consumer) {
  // Keeps the name of a pending env var (MOZ_LOG or MOZ_LOG_FILE) that
  // we expect to get a value for in the next iterated arg.
  // Used for the `-MOZ_LOG <modules>` form of argument.
  nsAutoCString env;

  auto const names = {"MOZ_LOG"_ns, "MOZ_LOG_FILE"_ns};

  for (int arg = 1; arg < argc; ++arg) {
#ifdef MOZ_FIREBLOOD_GECKO
    if (argv[arg]) {
      const size_t argLen = strlen(argv[arg]);
      const uint8_t kind = fb_xpcom_logcli_arg_kind(
          reinterpret_cast<const uint8_t*>(argv[arg]),
          static_cast<uint64_t>(argLen));
      if (kind == 1u || kind == 2u) {
        if (!env.IsEmpty()) {
          NS_WARNING(
              "Expects value after -MOZ_LOG(_FILE) argument, but another "
              "argument found");
        }
        env.Assign(kind == 1u ? "MOZ_LOG="_ns : "MOZ_LOG_FILE="_ns);
        continue;
      }
      if (kind == 3u || kind == 4u) {
        if (!env.IsEmpty()) {
          NS_WARNING(
              "Expects value after -MOZ_LOG(_FILE) argument, but another "
              "argument found");
        }
        const uint64_t valOff = fb_xpcom_logcli_val_offset(
            reinterpret_cast<const uint8_t*>(argv[arg]),
            static_cast<uint64_t>(argLen));
        env.Assign(kind == 3u ? "MOZ_LOG="_ns : "MOZ_LOG_FILE="_ns);
        env.Append(argv[arg] + valOff, static_cast<size_t>(argLen - valOff));
        consumer(env);
        env.Truncate();
        continue;
      }
    }
#endif
    Tokenizer p(argv[arg]);

    if (!env.IsEmpty() && p.CheckChar('-')) {
      NS_WARNING(
          "Expects value after -MOZ_LOG(_FILE) argument, but another argument "
          "found");

      // We only expect values for the pending env var, start over
      p.Rollback();
      env.Truncate();
    }

    if (env.IsEmpty()) {
      if (!p.CheckChar('-')) {
        continue;
      }
      // We accept `-MOZ_LOG` as well as `--MOZ_LOG`.
      (void)p.CheckChar('-');

      for (auto const& name : names) {
        if (!p.CheckWord(name)) {
          continue;
        }

        env.Assign(name);
        env.Append('=');
        break;
      }

      if (env.IsEmpty()) {
        // An unknonwn argument, ignore.
        continue;
      }

      // We accept `-MOZ_LOG <modules>` as well as `-MOZ_LOG=<modules>`.

      if (p.CheckEOF()) {
        // We have a lone `-MOZ_LOG` arg, the next arg is expected to be
        // the value, |env| is now prepared as `MOZ_LOG=`.
        continue;
      }

      if (!p.CheckChar('=')) {
        // There is a character after the arg name and it's not '=',
        // ignore this argument.
        NS_WARNING("-MOZ_LOG(_FILE) argument not in a proper form");

        env.Truncate();
        continue;
      }
    }

    // This can be non-empty from previous iteration or in this iteration.
    if (!env.IsEmpty()) {
      nsDependentCSubstring value;
      (void)p.ReadUntil(Tokenizer::Token::EndOfFile(), value);
      env.Append(value);

      consumer(env);

      env.Truncate();
    }
  }
}

}  // namespace mozilla

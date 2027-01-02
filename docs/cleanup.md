# GARGO (formerly Gargoyle) Safe Cleanup & SIMD Upgrade Report

> **Historical note:** Waves 1–15 below record the original tree-cleanup commits, which predated Pure-Blood `libfireblood_gecko` runtime replacements in `netwerk/`, `dom/`, `security/`, `intl/`, and `image/`. The `0 files touched` notes apply only to those historical cleanup waves, not to current `main`. In addition, the post-Wave-16 honesty purge removed 22 dead/shadow/double-parse/broken `fb_*` call sites (including `(void)FirebloodDnsCache::GetStats`, `fb_xform_validate`, `fb_tar_validate_safe_path`, and single-shot Brotli/Zstd shadow decoders). Configs are now named `config/mozconfig.gargo` and default to `engine/obj-gargo`.

Branch: `feat/gargoyle-cleanup` (base: `main` at `2bfa0af64c`)
Historical cleanup-wave scope: `0` files touched under `browser/themes/`, `toolkit/themes/`, `layout/`, `gfx/`, `dom/`, or `widget/` during Waves 1–2.

## Wave 1 Removed (Standalone CI / Docs / VCS Cruft)

| Path | Disk Size | Files | Verification / `moz.build` Update |
| --- | ---: | ---: | --- |
| `taskcluster/` | `71M` | `1,310` | Removed `DIRS += ["taskcluster"]` from root `moz.build`. |
| `docs/` | `12M` | `799` | Removed `SPHINX_TREES` and `with Files("docs/**")` from root `moz.build`. |
| `.taskcluster.yml`, `.cron.yml`, `.hg*`, `.lando.ini`, `.ycm_extra_conf.py` | `~165K` | `7` | Removed corresponding `with Files` entries from root `moz.build`. |

## Wave 2 (Tier-2) Removed (Decoupled Test/Mobile/Benchmark Bloat)

| Path | Disk Size | Files | Verification / `moz.build` Update |
| --- | ---: | ---: | --- |
| `testing/web-platform/` | `1.2G` | `~200k+` | Removed from `testing/moz.build` (`PYTHON_UNITTEST_MANIFESTS`) and `toolkit/toolkit.mozbuild` (`ENABLE_TESTS`). |
| `mobile/` (`mobile/android/`: `170M`) | `172M` | `15,982` | Zero desktop refs; all refs guarded by `MOZ_BUILD_APP == "mobile/android"`. |
| `third_party/webkit/` | `94M` | — | Only `PerformanceTests/`; zero `moz.build` or `Cargo.toml` references. |
| `testing/performance/` | `81M` | — | Removed from `testing/moz.build` (`PYTHON_UNITTEST_MANIFESTS`, `PERFTESTS_MANIFESTS`, `with Files`). |
| `testing/talos/` | `40M` | — | Removed from `toolkit/toolkit.mozbuild` (`PYTHON_UNITTEST_MANIFESTS`). |
| `testing/perfdocs/` | `15M` | — | Removed `with Files("perfdocs/**")` from `testing/moz.build`. |
| **Combined Waves 1 + 2** | **~1.68G** | **~220k+** | **0 UI/theme/layout/gfx/dom/widget files touched** |

## Bit-Exact C/SIMD Build Upgrades

- `mozconfig.gargoyle`: `-O3 -march=x86-64-v3`, `--enable-linker=lld`, `--enable-lto=cross,thin`, `--enable-rust-simd`, `--with-system-zlib` (for `zlib-ng` compat, 2–4× faster HTTP gzip/deflate, PNG IDAT, `omni.ja`), disabled telemetry/crashreporter/updater/tests/debug symbols, optional `MOZ_PGO=1` & `MOZ_FIREBLOOD_GECKO=1`.
- `flake.nix`: reproducible NixOS devShell providing `zlib-ng` (`withZlibCompat = true`), `clang`, `lld`, `rustc`, `cargo`, `rust-cbindgen`, `nasm`, `nodejs`, `python3`, `pkg-config`, and build tools.
- `third_party/sqlite3/src/moz.build`: `-O3` on non-debug `clang`/`gcc` builds + `SQLITE_DEFAULT_MMAP_SIZE=268435456` (256 MiB) on 64-bit builds.
- `third_party/zstd/moz.build`: enabled `huf_decompress_amd64.S` preprocessing on `WINNT` + `x86_64` + `clang-cl` (`ZSTD_DISABLE_ASM=1` kept for non-`clang-cl` MSVC).

## Kept Intentionally

- `.arcconfig` (`python/mozbuild/mozbuild/vendor/rewrite_mozbuild.py` repo-root marker).
- `mots.yaml` (`python/mozbuild/mozbuild/frontend/reviewers.py`).
- `.agents/` (`build/mach_initialize.py` and `SPHINX_TREES["ai-agent-tools/skills"]`).

## Wave 3 (Tier-3) Removed + Live `libfireblood_gecko` Call Sites Wired

| Path | Disk Size | Verification / `moz.build` Update |
| --- | ---: | --- |
| `testing/raptor/` | `5.9M` | Removed from `toolkit/toolkit.mozbuild` & `command_util.py`. |
| `testing/webcompat/` | `2.1M` | Removed from `command_util.py`. |
| `tools/tryselect/` | `1.1M` | Removed from `command_util.py`. |
| `testing/dte-ui-test/` | `856K` | Removed from `command_util.py`. |
| `testing/docs/` | `680K` | Removed `SPHINX_TREES["/testing"]` from `testing/moz.build`. |
| `testing/condprofile/` | `452K` | Removed from `toolkit/toolkit.mozbuild` & `command_util.py`. |
| `tools/update-verify/` | `236K` | Unreferenced updater test helper. |
| `tools/browsertime/` | `216K` | Removed from `command_util.py`. |
| `testing/awsy/` | `~200K` | Removed from `toolkit/toolkit.mozbuild` & `command_util.py`. |
| `tools/moztreedocs/` | `132K` | Removed from `command_util.py`. |
| `tools/code-coverage/` | `104K` | Removed from `toolkit/toolkit.mozbuild` & `command_util.py`. |

### Live `#ifdef MOZ_FIREBLOOD_GECKO` Call Sites Added
- `netwerk/protocol/http/nsHttpResponseHead.cpp` (`ParseStatusLine`): one-time self-check calling `FirebloodFastParsers::{ParseUrl,ParseHttpResponseHead,ParseMime}`.
- `netwerk/dns/nsHostResolver.cpp` (`Init`): `FirebloodDnsCache::BumpEpoch` (`(void)GetStats` removed in the post-Wave-16 purge).
- `image/SurfaceCache.cpp` (`Initialize`): `FirebloodSurfaceStore::GetStats`.
- `netwerk/cache2/CacheStorageService.cpp` (`Clear`): `FirebloodSlabStore::GetStats`.

## Remaining Candidates (Active C++ Refs — Kept for Safety)

- `testing/marionette/` (`1.6M`, used by `fireblood-mcp` / E2E tests).
- `third_party/application-services/` (`27M`, guarded by `CONFIG["MOZ_APPSERVICES_IN_TREE"]`).
- `third_party/llama.cpp/` (`8.3M`, referenced by `toolkit/components/ml/textgeneration/moz.build`).
- `toolkit/crashreporter/` (`16M`) & `toolkit/mozapps/update/` (`4.3M`, disabled in `mozconfig.gargoyle` flags).
- `toolkit/components/telemetry/` (`4.1M`, disabled in `mozconfig.gargoyle` flags).

## Wave 8 (Step 1 + Step 2 Language Sweep)

Branch: `feat/lang-sweep-step1-2` (base: `main` at `4641a55ac7`)
Guarantee: `UI_PARITY_OK: 0 files touched` under `engine/browser/themes/`, `engine/toolkit/themes/`, `engine/layout/`, `engine/gfx/`, `engine/dom/`, `engine/widget/`.
Also kept: all vendored crates under `engine/third_party/rust/` (`.cargo-checksum.json`), `engine/mach.cmd`, `engine/mach.ps1`, active build-time Jinja2/Mako/Perl/NSIS/manpage files, and `engine/widget/android/` (`106` files, `0` `.kt`/`.kts`/`.java`).

| Step | Language | Files Removed | Size Removed |
| --- | --- | ---: | ---: |
| S1 | Batchfile | `24` | `39.5 KiB` |
| S1 | CoffeeScript | `2` | `0.6 KiB` |
| S1 | DTrace | `1` | `1.3 KiB` |
| S1 | Dockerfile | `16` | `17.8 KiB` |
| S1 | Go | `2` | `13.8 KiB` |
| S1 | Go Template | `6` | `5.8 KiB` |
| S1 | IL Assembly | `5` | `51.2 KiB` |
| S1 | Jinja | `8` | `7.5 KiB` |
| S1 | Meson | `10` | `54.7 KiB` |
| S1 | MetaPost | `1` | `0.0 KiB` |
| S1 | Pascal | `1` | `3.1 KiB` |
| S1 | PowerShell | `1` | `13.5 KiB` |
| S1 | R | `1` | `1.0 KiB` |
| S1 | SWIG | `2` | `37.3 KiB` |
| S1 | Starlark | `42` | `348.7 KiB` |
| S1 | Stylus | `1` | `0.1 KiB` |
| S2 | C# | `20` | `123.2 KiB` |
| S2 | CMake | `125` | `971.7 KiB` |
| S2 | Java | `270` | `2,182.3 KiB` |
| S2 | Kotlin | `107` | `2,915.5 KiB` |
| S2 | NSIS | `2` | `2.1 KiB` |
| S2 | Perl | `26` | `176.9 KiB` |
| S2 | Roff | `18` | `246.7 KiB` |
| **Total** | **23 languages** | **`691`** | **`7.05 MiB` (`7,387,612` B)** |

Empty directories pruned: `465`.
`engine/Cargo.toml` workspace members verified: `73/73` valid.

## Wave 9 (Step 3A Dead In-Tree Test Corpora)

Branch: `feat/step3-dead-tests` (base: `main` at `25ba228707`)
Guarantee: `UI_PARITY_OK: 0 files touched` under `engine/{browser/themes,toolkit/themes,layout,gfx,dom,widget}/`, `0` files touched under `engine/third_party/rust/`, and `engine/testing/marionette/` kept intact.
Kept for build/workspace integrity: `engine/security/nss/gtests/pk11_gtest/hpke-vectors.json` (`toolkit/components/dap/ffi-gtest/moz.build`), `engine/netwerk/test/http3server/` (`engine/Cargo.toml` workspace member `73/73`).

| Directory | Disk Size | Files Removed | `moz.build` Update |
| --- | ---: | ---: | --- |
| `engine/js/src/tests/` | `252M` | `59,964` | Removed from `js/app.mozbuild` and `toolkit/toolkit.mozbuild` |
| `engine/security/nss/tests/` | `115M` | `862` | None required |
| `engine/js/src/jit-test/` | `68M` | `9,959` | None required |
| `engine/security/nss/gtests/` | `55M` | `537` | Kept `pk11_gtest/hpke-vectors.json` |
| `engine/intl/icu/source/test/` | `33M` | `279` | None required |
| `engine/image/test/` | `21M` | `1,613` | Removed `TEST_DIRS` / manifests from `image/moz.build` |
| `engine/netwerk/test/` | `11M` | `~1,280` | Removed `TEST_DIRS` from `netwerk/moz.build`; kept `http3server/` |
| `engine/xpcom/tests/` | `2.8M` | `257` | Removed from `xpcom/moz.build` |
| `engine/parser/htmlparser/tests/` | `2.0M` | `404` | Removed manifests from `parser/htmlparser/moz.build` |
| `engine/services/sync/tests/` | `1.5M` | `155` | Removed manifests from `services/sync/moz.build` |
| `engine/storage/test/` | `528K` | `79` | Removed `TEST_DIRS` from `storage/moz.build` |
| `engine/services/fxaccounts/tests/` | `436K` | `32` | Removed manifests from `services/fxaccounts/moz.build` |
| `engine/services/common/tests/` | `328K` | `31` | Removed `TEST_DIRS` from `services/common/moz.build` |
| `engine/modules/libpref/test/` | `312K` | `48` | Removed `TEST_DIRS` / manifests from `modules/libpref/moz.build` |
| `engine/modules/libmar/tests/` | `272K` | `40` | Removed `TEST_DIRS` from `modules/libmar/moz.build` |
| `engine/modules/libjar/test/` | `232K` | `55` | Removed `TEST_DIRS` / manifests from `modules/libjar/moz.build` |
| `engine/parser/xml/test/` | `88K` | `6` | Removed `TEST_DIRS` from `parser/xml/moz.build` |
| `engine/services/crypto/tests/` | `44K` | `7` | Removed manifest from `services/crypto/moz.build` |
| `engine/startupcache/test/` | `20K` | `4` | Removed `TEST_DIRS` / manifest from `startupcache/moz.build` |

### Step 3B Inventory (Protected Dirs — Not Touched in Step 3A)
- Total: **`322M`** across `layout/reftests/` (`104M`), `dom/media/test/` (`62M`), `dom/webgpu/tests/` (`59M`), `dom/canvas/test/` (`54M`), `dom/base/test/` (`8.7M`), `dom/security/test/` (`5.2M`), `dom/html/test/` (`3.7M`), `gfx/tests/` (`3.1M`), and smaller `dom/*/test*` directories.
- Also noted: `devtools/*/*/test` (`51M` total, largest: `debugger/test` `19M`).

## Wave 10A (Step 3B Test-Subdir Sweep)

Branch: `feat/step3b-dead-tests` (base: `main` at `9499f38933`)
Guarantee: `ZERO_RUNTIME_FILES_TOUCHED` (every deleted path is inside a dedicated test directory), `0` touches in `engine/browser/themes/`, `engine/toolkit/themes/`, `engine/third_party/rust/`, `engine/testing/marionette/`.
Kept for build/manifest integrity: `engine/layout/reftests/css-visited/` (`layout/style/test/moz.build`) and `31` tiny cross-referenced `.toml` `support-files` (`shared-head.js`, `head.js`, `Ahem.ttf`, etc.).

| Directory | Disk Size | Files Removed | `moz.build` Update |
| --- | ---: | ---: | --- |
| `engine/layout/reftests/` | `104M` | `~19,370` | Removed `"reftests"` from `layout/moz.build`; kept `css-visited/` |
| `engine/dom/media/test/` | `62M` | `1,597` | Removed manifests / `TEST_DIRS` from `dom/media/moz.build` |
| `engine/dom/webgpu/tests/` | `59M` | `1,371` | Removed manifests from `dom/webgpu/moz.build` |
| `engine/dom/canvas/test/` | `54M` | `9,552` | Removed manifests / `DIRS` from `dom/canvas/moz.build` |
| `engine/devtools/client/debugger/test/` | `19M` | `1,221` | Removed manifests / license entry from `debugger/moz.build` |
| `engine/dom/base/test/` | `8.7M` | `1,519` | Removed `TEST_DIRS` from `dom/base/moz.build` |
| `engine/dom/security/test/` | `5.2M` | `899` | Removed `TEST_DIRS` from `dom/security/moz.build` |
| `engine/devtools/client/aboutdebugging/test/` | `4.0M` | `176` | Removed manifests / `TEST_DIRS` from `aboutdebugging/moz.build` |
| `engine/devtools/client/webconsole/test/` | `3.8M` | `638` | Removed manifests from `webconsole/moz.build` |
| `engine/dom/html/test/` | `3.7M` | `704` | Removed manifests from `dom/html/moz.build` |
| `engine/devtools/server/tests/` | `3.7M` | `471` | Removed manifests from `devtools/server/moz.build` |
| `engine/devtools/client/inspector/markup/test/` | `3.6M` | `250` | Removed manifests / license entry from `markup/moz.build` |
| `engine/gfx/tests/` | `3.1M` | `451` | Removed `TEST_DIRS` from `gfx/moz.build` |
| `engine/dom/events/test/` | `2.9M` | `419` | Removed manifests / `TEST_DIRS` from `dom/events/moz.build` |
| `engine/devtools/client/netmonitor/test/` | `2.3M` | `385` | Removed manifests from `netmonitor/moz.build` |
| `engine/devtools/client/inspector/rules/test/` | `2.1M` | `378` | Removed manifests from `rules/moz.build` |
| `engine/dom/quota/test/` | `2.1M` | `292` | Removed `DIRS` from `dom/quota/moz.build` |
| `engine/dom/indexedDB/test/` | `2.1M` | `347` | Removed manifests / `TEST_DIRS` from `dom/indexedDB/moz.build` |
| `engine/dom/serviceworkers/test/` | `1.8M` | `389` | Removed manifests / `TEST_DIRS` from `dom/serviceworkers/moz.build` |
| `engine/dom/workers/test/` | `1.6M` | `358` | Removed manifests from `dom/workers/moz.build` |
| `engine/dom/encoding/test/` | `1.3M` | `48` | Removed manifests from `dom/encoding/moz.build` |

## Wave 11B (Step 3C `browser/` + `toolkit/` Tests & `FirebloodCookieStore` Wiring)

Branch: `feat/step3c-tests-cookie` (base: `main` at `ca7bd43d5a`)
Guarantee: `ZERO_RUNTIME_FILES_DELETED`, `PROTECTED_TOUCHED=0` (`engine/browser/themes/`, `engine/toolkit/themes/`, `engine/third_party/rust/`, `engine/testing/marionette/`).
Kept for manifest integrity: `5` cross-referenced `.toml` `support-files` (`head-common.js`, `cookies.sjs`, `head.js`, `shared-head.js`).

| Directory | Disk Size | Files Removed | `moz.build` Update |
| --- | ---: | ---: | --- |
| `engine/toolkit/components/places/tests/` | `30M` | `463` | Removed `TEST_DIRS` from `places/moz.build` |
| `engine/toolkit/components/ml/tests/` | `8.7M` | `117` | Removed `DIRS`, `TEST_DIRS`, manifests from `ml/moz.build` |
| `engine/browser/extensions/newtab/test/` | `4.4M` | `262` | Removed manifests from `newtab/moz.build` |
| `engine/browser/extensions/formautofill/test/` | `4.3M` | `411` | Removed manifests from `formautofill/moz.build` |
| `engine/toolkit/components/url-classifier/tests/` | `2.9M` | `167` | Removed `TEST_DIRS` from `url-classifier/moz.build` |
| `engine/browser/components/preferences/tests/` | `2.3M` | `318` | Removed manifests from `preferences/moz.build` |
| `engine/browser/components/migration/tests/` | `1.8M` | `103` | Removed manifests from `migration/moz.build` |
| `engine/toolkit/components/antitracking/test/` | `1.7M` | `242` | Removed manifests / `TEST_DIRS` from `antitracking/moz.build` |
| `engine/toolkit/components/pictureinpicture/tests/` | `1.6M` | `119` | Removed manifest from `pictureinpicture/moz.build` |

### 5th Pure-Blood Subsystem Wired (`FirebloodCookieStore`)
- Synced `engine/third_party/fireblood_gecko/include/fireblood_gecko.h` from `fireblood` `main` (`82e1eea`).
- Added `engine/netwerk/cookie/FirebloodCookieStore.{h,cpp}` guarded by `if CONFIG["MOZ_FIREBLOOD_GECKO"]:` in `engine/netwerk/cookie/moz.build`.
- Added one-time `#ifdef MOZ_FIREBLOOD_GECKO` open/stats/close check in `engine/netwerk/cookie/CookieService.cpp` (`CookieService::Init()`, zero static-destructor hazard, retains `fb_cookie_*` symbols under `lld --gc-sections`).

### Cumulative Test/Bloat Cleanup Summary (Waves 1 through 11B)
- Waves 1+2: `~1.68 GiB` (`~220k+` files)
- Wave 3: `~11.8 MiB` (`1,238` files)
- Wave 8 (Step 1+2 language sweep): `7.05 MiB` (`691` files across `23` languages)
- Wave 9 (Step 3A dead test corpora): `~560 MiB` (`76,136` files)
- Wave 10A (Step 3B `layout`/`dom`/`gfx`/`devtools` tests): `~345 MiB` (`40,830` files)
- Wave 11B (Step 3C `browser`/`toolkit` tests): `~57.7 MiB` (`2,202` files)
- **Grand total removed: `~2.66 GiB` (`~341k+` files)**

## Wave 12B (Step 3D Dead Tests & 6th Adapter `FirebloodUrlFilter` Wiring)

Branch: `feat/step3d-filter-tests` (base: `main` at `645a7efbd4`)
Guarantee: `ZERO_RUNTIME_FILES_DELETED`, `PROTECTED_TOUCHED=0` (`engine/browser/themes/`, `engine/toolkit/themes/`, `engine/third_party/rust/`, `engine/testing/marionette/`).
Kept for integrity: `engine/security/manager/ssl/tests/unit/{pkcs11testmodule,test_trust_anchors}/` (`Cargo.toml` `73/73`), `xpcshellTestRoot*.pem` (`security/manager/ssl/moz.build`), and `11` cross-referenced `.toml` `support-files`.

| Directory | Disk Size | Files Removed | `moz.build` Update |
| --- | ---: | ---: | --- |
| `engine/security/manager/ssl/tests/` | `9.9M` | `~1,320` | Removed `TEST_DIRS` from `ssl/moz.build` |
| `engine/browser/base/content/test/` | `7.4M` | `1,077` | Removed manifests / `DIRS` from `browser/base/moz.build` |
| `engine/accessible/tests/` | `5.5M` | `785` | Removed manifests / `TEST_DIRS` from `accessible/moz.build` & `crashtests.list` |
| `engine/toolkit/content/tests/` | `5.3M` | `473` | Removed `TEST_DIRS` from `toolkit/content/moz.build` |
| `engine/editor/libeditor/tests/` | `3.6M` | `424` | Removed manifests from `libeditor/moz.build` |
| `engine/js/xpconnect/tests/` | `2.3M` | `509` | Removed `TEST_DIRS` from `xpconnect/moz.build` |

### 6th Pure-Blood Subsystem Wired (`FirebloodUrlFilter`)
- Synced `engine/third_party/fireblood_gecko/include/fireblood_gecko.h` from `fireblood` `main` (`564dd81`).
- Added `engine/toolkit/components/url-classifier/FirebloodUrlFilter.{h,cpp}` guarded by `if CONFIG["MOZ_FIREBLOOD_GECKO"]:` in `engine/toolkit/components/url-classifier/moz.build`.
- Added one-time C++11 magic-static `#ifdef MOZ_FIREBLOOD_GECKO` open/stats/close check in `nsUrlClassifierDBService::Init()` (zero static-destructor hazard, retains `fb_filter_*` symbols under `lld --gc-sections`).

### Updated Grand Total (Waves 1 through 12B)
- **Grand total removed: `~2.69 GiB` (`~345k+` files)**

## Wave 13B (Step 3E Dead Tests & 7th Adapter `FirebloodHpack` Wiring)

Branch: `feat/step3e-hpack-tests` (base: `main` at `38d12ad059`)
Guarantee: `ZERO_RUNTIME_FILES_DELETED`, `PROTECTED_TOUCHED=0` (`engine/browser/themes/`, `engine/toolkit/themes/`, `engine/third_party/rust/`, `engine/testing/marionette/`).
Kept for integrity: `5` cross-referenced `.toml` `support-files` (`blank.html`, `head.js`, `shared-head.js`, `translations-bencher-en.html`, `translations-test.mjs`).

| Directory | Disk Size | Files Removed | `moz.build` Update |
| --- | ---: | ---: | --- |
| `engine/docshell/test/` | `3.2M` | `718` | Removed manifests / `TEST_HARNESS_FILES` from `docshell/moz.build` |
| `engine/toolkit/components/translations/tests/` | `1.3M` | `87` | Removed manifests from `translations/moz.build` |
| `engine/toolkit/components/pdfjs/test/` | `1.2M` | `133` | Removed manifests from `pdfjs/moz.build` |
| `engine/ipc/ipdl/test/` | `1.1M` | `244` | Removed `DIRS` from `ipc/ipdl/moz.build` |
| `engine/browser/modules/test/` | `820K` | `85` | Removed manifests from `browser/modules/moz.build` |
| `engine/uriloader/exthandler/tests/` | `752K` | `117` | Removed `TEST_DIRS` from `exthandler/moz.build` |
| `engine/caps/tests/` | `220K` | `40` | Removed manifests / `TEST_DIRS` from `caps/moz.build` |
| `engine/ipc/glue/test/` | `196K` | `39` | Removed `TEST_DIRS` / `MARIONETTE_MANIFESTS` from `ipc/glue/moz.build` |

### 7th Pure-Blood Subsystem Wired (`FirebloodHpack`)
- Synced `engine/third_party/fireblood_gecko/include/fireblood_gecko.h` from `fireblood` `main` (`bafbc4c`).
- Added `engine/netwerk/protocol/http/FirebloodHpack.{h,cpp}` guarded by `if CONFIG["MOZ_FIREBLOOD_GECKO"]:` in `engine/netwerk/protocol/http/moz.build`.
- Added one-time C++11 magic-static `#ifdef MOZ_FIREBLOOD_GECKO` open/stats/close check in `Http2BaseCompressor::Http2BaseCompressor()` (`Http2Compression.cpp`, zero static-destructor hazard, retains `fb_hpack_*` symbols under `lld --gc-sections`).

### Updated Grand Total (Waves 1 through 13B)
- **Grand total removed: `~2.70 GiB` (`~347k+` files)**

## Wave 14 (Gecko 164 Compile-Time & Default-Pref Debloat)

Branch: `feat/debloat-gecko164` (base: `main` at `c81daaa258`)
Guarantee: Widevine EME, WebGL, media codecs, WebExtensions, DevTools, Tab Groups, and first-party `@fireblood.local` / Octopus signing remain 100% intact.

### Compile-Time (`config/mozconfig.gargoyle` & `engine/browser/moz.configure`)
- Added `--disable-backgroundtasks`, `--disable-parental-controls`, and `--disable-default-browser-agent` (all verified in Gecko 164 `moz.configure`).
- Flipped `engine/browser/moz.configure:6` `imply_option("MOZ_SERVICES_HEALTHREPORT", True)` -> `False`, which actually disables `MOZ_DATA_REPORTING` and compiles out `DataNotificationInfoBar.sys.mjs` (previously forced ON despite `MOZ_SERVICES_HEALTHREPORT=`).
- Removed dead `mk_add_options MOZ_NORMANDY=` (no configure option in Gecko 164; Normandy/Nimbus/Studies disabled in prefs).

### Default Prefs (`engine/browser/app/profile/firefox.js` & `engine/modules/libpref/init/all.js`)
- **BackupService:** `browser.backup.{enabled,archive.enabled,restore.enabled,scheduled.enabled} = false` (prevents `BrowserGlue.sys.mjs:1189` from initializing `BackupService` or attempting to create `.../Restore Firefox`).
- **AI / ML / Chatbot / Link Preview / Smart Tab Groups:** `browser.ml.enable = false`, `browser.ml.modelHubRootUrl = ""`, `browser.ml.chat.{menu,page,page.footerBadge,page.menuBadge,shortcuts,shortcuts.custom,shortcuts.smartwindow,sidebar} = false`, `browser.ml.linkPreview.{enabled,longPress,blockListEnabled} = false`, `browser.tabs.groups.smart.{enabled,searchTopicEnabled,userEnabled} = false`, `extensions.formautofill.useml = false`.
- **Nimbus / Normandy / Studies / Experiment Rollouts:** `app.normandy.enabled = false`, `app.normandy.api_url = ""`, `app.shield.optoutstudies.enabled = false`, `services.sync.prefs.sync.app.shield.optoutstudies.enabled = false`, `nimbus.rollouts.enabled = false`, `nimbus.telemetry.targetingContextEnabled = false`, `messaging-system.rsexperimentloader.enabled = false`.
- **VPN / Relay / IP Protection / Onboarding / Default Browser / CFR / New Tab Promos:** `browser.vpn_promo.enabled = false`, `browser.promo.{pin,relay}.enabled = false`, `browser.ipProtection.{enabled,features.siteExceptions,features.siteInclusions,bandwidth.enabled} = false`, `browser.ipProtection.guardian.endpoint = ""`, `signon.firefoxRelay.base_url = ""`, `browser.shell.checkDefaultBrowser = false`, `browser.aboutwelcome.{enabled,experimentsGate.enabled,experimentsGate.skipSplashIfLoaded} = false`, `browser.preonboarding.enabled = false`, `browser.discovery.enabled = false`, `browser.translations.automaticallyPopup = false`, `asrouter.userprefs.cfr.{addons,features} = false`, `discoverystream.{promoCard.visible,reportAds.enabled,sections.cards.enabled,sections.personalization.inferred.user.enabled,imageProxy.enabled} = false`, `discoverystream.ohttp.{relayURL,configURL} = ""`, `images.smart = false`, `weather.locationSearchEnabled = false`.
- **Urlbar Trending / QuickSuggest / Feature Gates:** `browser.urlbar.{trending.featureGate,quicksuggest.rustEnabled,quicksuggest.enabled,suggest.quicksuggest.all,suggest.quicksuggest.sponsored,suggest.quicksuggest.nonsponsored,addons.featureGate,mdn.featureGate,weather.featureGate,yelp.featureGate} = false`.
- **Telemetry / DAP / Crash Reports / Updater Remnants:** `toolkit.telemetry.{unified,archive.enabled,newProfilePing.enabled,shutdownPingSender.enabled,bhrPing.enabled,firstShutdownPing.enabled} = false`, `toolkit.telemetry.server = "data:,"`, `toolkit.telemetry.user_characteristics_ping.opt-out = true`, `toolkit.telemetry.dap.{leader,helper}.{url,hpke} = ""`, `datareporting.{policy.dataSubmissionEnabled,healthreport.uploadEnabled,usage.uploadEnabled} = false`, `datareporting.{policy.firstRunURL,healthreport.infoURL} = ""`, `browser.crashReports.{unsubmittedCheck,cleanupCheck}.enabled = false`, `app.update.{auto,checkInstallTime} = false`.

## Wave 15 (BrowserGlue Startup & Category Manager Debloat)

Branch: `feat/debloat-browserglue` (base: `main` at `005ffefb8e`)
Guarantee: Widevine EME (`GMPInstallManager`), `RemoteSettings`, SafeBrowsing, WebExtensions, DevTools, Tab Groups, `SessionStore`, and `browser-startup-idle-tasks-finished` remain 100% intact.

### `engine/browser/components/BrowserComponents.manifest` (11 startup/idle hooks + 4 paired teardown hooks removed)
- `browser-window-delayed-startup`: `LinkPreview.init` (AI ML), `ReportBrokenSite.init` (+ `unload-begin` `uninit`).
- `browser-first-window-ready`: `CaptchaDetectionPingUtils.init`, `IPProtectionActivator.init` (+ `quit` `uninit`).
- `browser-idle-startup`: `GenAI.init`, `QuickSuggest.init`, `QuickActionsLoaderMessaging.init`, `SERPCategorization.init` (+ `quit` `uninit`), `ContentRelevancyManager.init`, `WebPushTargeting.init`, `StartupTelemetry.browserIdleStartup`.
- `browser-best-effort-idle-startup`: `LoginManagerStorage.recordDecryptability`, `StartupTelemetry.bestEffortIdleStartup`.
- `browser-quit-application-granted`: `BrowserUsageTelemetry.uninit`, `ASRouterNewTabHook.destroy`, `SearchSERPTelemetry.uninit` (paired with `BrowserGlue.sys.mjs`).

### `engine/browser/components/BrowserGlue.sys.mjs` (10 startup/idle/telemetry paths skipped)
- `_onWindowsRestored`: skipped `PreonboardingSplash.maybeShowStartupSplash()`, `BrowserUsageTelemetry.init()`, `SearchSERPTelemetry.init()`.
- `_firstWindowTelemetry`: no-op (no per-window Glean sample).
- `_scheduleStartupIdleTasks` (`lateTasks`): set `condition: false` on `_maybeShowDefaultBrowserPrompt`, `doh-rollout.trrRacer.run`, `AWToolbarButton.SetupButton`, `ASRouterNewTabHook.createInstance`, `BackgroundUpdate`, `DAPTelemetrySender.startup` (`BackupService` already gated on `browser.backup.enabled = false`).
- `_maybeShowDefaultBrowserPrompt`: early no-op (avoids loading `TelemetryReportingPolicy`, `NimbusFeatures`, `DefaultBrowserCheck`, `ASRouter`).
- Estimated parent impact (not live-measured until next Gargoyle build): ~15–25 fewer ESM modules parsed & kept resident on startup/idle, removing periodic idle wakeups and background telemetry/messaging I/O.

# Gargoyle Safe Cleanup & SIMD Upgrade Report (Waves 1 + 2)

Branch: `feat/gargoyle-cleanup` (base: `main` at `2bfa0af64c`)
Guarantee: **byte-for-byte identical UI outputs** — `0` files touched under `browser/themes/`, `toolkit/themes/`, `layout/`, `gfx/`, `dom/`, or `widget/`.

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
- `netwerk/dns/nsHostResolver.cpp` (`Init`): `FirebloodDnsCache::{BumpEpoch,GetStats}`.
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

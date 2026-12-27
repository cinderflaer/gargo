# Gargoyle Safe Cleanup Report (Wave 1)

Branch: `feat/gargoyle-cleanup` (base: `main` at `2bfa0af64c`)
Guarantee: **zero UI/rendering changes** — `0` files touched under `browser/themes/`, `toolkit/themes/`, `layout/`, `gfx/`, `dom/`, or `widget/`.

## Wave 1 Removed (Verified Unreferenced by Desktop Configure/Build)

Every target below was checked with `rg` across `moz.build`, `moz.configure`, `configure.py`, `Makefile.in`, `client.mk`, `Cargo.toml`, `python/mozbuild/`, `build/`, and `mach` before removal.

| Path | Disk Size | File Count | Verification / `moz.build` Update |
| --- | ---: | ---: | --- |
| `taskcluster/` | `71M` | `1,310` | `taskcluster/moz.build` only declared `PYTHON_UNITTEST_MANIFESTS`, `SPHINX_TREES`, and `SCHEDULES`. Removed `DIRS += ["taskcluster"]` from root `moz.build`. Zero imports in configure/build. |
| `docs/` | `12M` | `799` | Only referenced by `SPHINX_TREES` and `with Files("docs/**")` in root `moz.build`; removed those entries. |
| `.taskcluster.yml` | `43K` | `1` | Taskcluster CI trigger; removed `with Files` entry in root `moz.build`. |
| `.cron.yml` | `18K` | `1` | Taskcluster cron schedule; removed `with Files` entry in root `moz.build`. |
| `.hg-annotate-ignore-revs` | `68K` | `1` | Mercurial blame ignore list; removed from root `moz.build`. |
| `.hgignore` | `12K` | `1` | Mercurial ignore file; removed from root `moz.build`. |
| `.hgtags` | `21K` | `1` | Mercurial tag list; removed from root `moz.build`. |
| `.lando.ini` | `1K` | `1` | Mozilla Lando config; removed from root `moz.build`. |
| `.ycm_extra_conf.py` | `2K` | `1` | Legacy YouCompleteMe editor config; removed from root `moz.build`. |
| **Total Wave 1** | **~83M** | **2,116** | **0 code/header/UI files touched** |

## Kept Intentionally (Safety Check Caught References)

- `.arcconfig`: Checked as a repo-root marker by `python/mozbuild/mozbuild/vendor/rewrite_mozbuild.py` (lines 570, 1331).
- `mots.yaml`: Referenced by `python/mozbuild/mozbuild/frontend/reviewers.py` (`MOTS_CONFIG_PATH = "mots.yaml"`).
- `.agents/`: Referenced by `build/mach_initialize.py` (lines 129–153) and `SPHINX_TREES["ai-agent-tools/skills"]`.

## Added

- `mozconfig.gargoyle`: Tuned desktop release config (`-O3`, `lld`, `--enable-rust-simd`, disables telemetry/crashreporter/updater/tests/debug symbols, optional `MOZ_FIREBLOOD_GECKO=1` hook).

## UI-Parity Guard Check

```sh
git diff --name-only main | grep -E '^(browser/themes|toolkit/themes|layout|gfx|dom|widget)/' || echo "UI_PARITY_OK: 0 files touched"
```

## Tier 2 & Tier 3 Cleanup Candidates (Require `./mach configure` Verification)

Not removed in Wave 1 because they are referenced by `moz.build`, `Cargo.toml`, or test harnesses; tackle in Wave 2 with a real `./mach configure` + desktop build check:

| Priority | Path | Disk Size | Notes / Touchpoints |
| --- | --- | ---: | --- |
| Tier 2 | `testing/web-platform/` | `1.2G` | Largest directory in repo (~200k+ files). Guard `testing/moz.build` behind `ENABLE_TESTS` before stripping. |
| Tier 2 | `mobile/` (`mobile/android/`: `170M`) | `172M` | `15,982` files. Unused on Linux desktop; audit `Cargo.toml`, `settings.gradle`, and `moz.build` references. |
| Tier 2 | `testing/performance/` | `81M` | Perf test harness corpora; audit `testing/moz.build`. |
| Tier 2 | `testing/talos/` | `40M` | Legacy Talos benchmark suite; audit `testing/moz.build`. |
| Tier 2 | `testing/perfdocs/` | `15M` | Performance test docs; audit `testing/moz.build`. |
| Tier 3 | `third_party/webkit/` | `94M` | Check desktop `moz.build` references before pruning unused platform/compat files. |
| Tier 3 | `third_party/application-services/` | `27M` | Only built when `CONFIG["MOZ_APPSERVICES_IN_TREE"]` is set (`moz.build:348`). |
| Tier 3 | `third_party/llama.cpp/` | `8.3M` | Optional local ML inference backend; verify `moz.build` guard before removing. |
| Tier 3 | `toolkit/components/telemetry/` | `4.1M` | `256` files. Disabled via `mozconfig.gargoyle` flags first; full removal requires stubbing `Telemetry.h`/XPIDL interfaces. |

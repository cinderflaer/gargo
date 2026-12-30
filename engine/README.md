# GARGO Engine (`engine/`)

Trimmed Gecko `164.0a1` desktop tree linked against the Pure-Blood static library
`libfireblood_gecko.a` (from [`cinderflaer/octopus`](https://github.com/cinderflaer/octopus)).
Build via the repo-root `Makefile` (`nix develop -c make build JOBS=8`), which uses
[`../config/mozconfig.gargo`](../config/mozconfig.gargo).

## 7-Domain Architecture Map

| Domain | Directories | Role |
| --- | --- | --- |
| 1. Build & Config | `build/`, `config/`, `python/`, `moz.build`, `moz.configure`, `configure*`, `mach`, `client.mk`, `GNUmakefile`, `Cargo.*`, `.cargo/`, `nsprpub/`, `mozglue/`, `mfbt/` | Configure, ThinLTO/x86-64-v3 toolchain, NSPR/MFBT primitives, `mozbuild` frontend. |
| 2. Runtime & IPC | `xpcom/`, `ipc/`, `hal/`, `memory/`, `startupcache/`, `storage/`, `modules/`, `services/`, `remote/`, `extensions/` | XPCOM, multi-process IPC, memory allocator, SQLite storage, `libjar` (`omni.ja`/`.xpi`), prefs. |
| 3. Networking & Security | `netwerk/`, `security/`, `uriloader/`, `caps/`, `docshell/` | HTTP/1.1–3, WebSocket, DNS, HSTS, CORS, CSP, SRI, URL parsing, NSS/TLS, `nsIOService`. |
| 4. DOM, HTML & Scripting | `dom/`, `parser/`, `js/`, `editor/`, `accessible/`, `intl/` | SpiderMonkey, HTML/XML/WebVTT parsers, Fetch/EventSource/MP4/Media, Fluent/BCP-47 locales. |
| 5. Style, Layout & Graphics | `servo/`, `layout/`, `gfx/`, `image/`, `widget/` | Stylo CSS engine, layout, WebRender, ICC/image codecs, GTK/Wayland desktop widget integration. |
| 6. Browser Shell & Tools | `browser/`, `chrome/`, `toolkit/`, `devtools/`, `xpfe/` | Desktop UI shell, XUL/chrome packaging, DevTools, Widevine EME, SafeBrowsing, SessionStore. |
| 7. Third-Party & Pure-Blood | `third_party/`, `third_party/fireblood_gecko/`, `media/`, `other-licenses/`, `testing/` | Vendored deps (incl. `third_party/rust/`), `fireblood_gecko.h` C-ABI header, media codecs. |

## Retained Upstream Sentinels

- `.arcconfig` (`144 B`): asserted as the tree-root sentinel by `python/mozbuild/mozbuild/vendor/rewrite_mozbuild.py`.
- `mobile/shared/modules/geckoview/metrics.yaml` (`8 KB`): referenced by `toolkit/components/glean/metrics_index.py`.
- `engine/obj-gargoyle/` (symlinked as `engine/obj-gargo/`): local build cache (gitignored).

See [`../docs/cleanup.md`](../docs/cleanup.md) for the full debloat and removal log.

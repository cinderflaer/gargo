# Security Policy

## Reporting a Vulnerability

Report security vulnerabilities privately through [GitHub Security Advisories](https://github.com/cinderflaer/gargoyle/security/advisories/new). Do not open public issues for unpatched security bugs.

Include:

- Affected component and commit SHA
- Minimal reproduction steps or proof of concept
- Expected versus actual behavior
- Build configuration (`config/mozconfig.gargoyle` overrides, NixOS vs Linux distro)

You will receive an acknowledgment as soon as the report is reviewed, followed by a fix timeline once triaged.

## Supported Versions

| Version | Supported |
| --- | --- |
| `main` (Gecko `164.0a1` + Fireblood `0.1.10`) | Yes |
| Older commits and unmerged branches | No |

## Security Scope

In scope for `cinderflaer/gargoyle`:

- Gargoyle build configuration and packaging (`flake.nix`, `config/mozconfig.gargoyle`, portable `$ORIGIN` tarball)
- `libfireblood_gecko` C-ABI boundary (`engine/third_party/fireblood_gecko/include/fireblood_gecko.h` and C++ adapters under `engine/image/`, `engine/netwerk/`)
- `engine/security/sandbox/linux/launch/SandboxLaunch.cpp` (`SIGRT62` preservation guard)
- Bundled `zlib-ng` compatibility linkage and SQLite mmap build flags
- Parser, cache, and allocator hardening in conjunction with [`cinderflaer/fireblood`](https://github.com/cinderflaer/fireblood)

For upstream Gecko engine vulnerabilities unrelated to Gargoyle changes, report directly to [Mozilla Security](https://www.mozilla.org/en-US/security/advisories/).

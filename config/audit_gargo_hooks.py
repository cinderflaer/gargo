#!/usr/bin/env python3
"""Read-only fail-loud audit gate for GARGO Pure-Blood C++ engine hooks.

Verifies every engine source/header file referencing MOZ_FIREBLOOD_GECKO or
Fireblood exports (excluding engine/third_party/ and engine/.claude/):
  1. Zero discarded `(void)fb_*` calls.
  2. Balanced `#if`/`#ifdef`/`#ifndef` vs `#endif` directives.
  3. Zero hardcoded host paths (`/home/...`, `/nix/store/...`, plus `/tmp/...`
     inside `MOZ_FIREBLOOD_GECKO` guards or `Fireblood*.cpp`).
  4. Every `fb_*` call is guarded by `MOZ_FIREBLOOD_GECKO` (or in a
     `moz.build`-gated `Fireblood*.cpp` unit).
  5. Any file outside a `FINAL_LIBRARY = "xul"` directory additionally guards
     every `fb_*` call with `defined(IMPL_LIBXUL)`.
  6. Every `fb_*` symbol called inside a Fireblood guard or `Fireblood*.cpp`
     is declared in `engine/third_party/fireblood_gecko/include/fireblood_gecko.h`.
  7. Zero duplicate `fb_*` declarations in `fireblood_gecko.h`.
  8. Optional `--octopus-header <path>` byte-identical parity check.
  9. Every source file including `fireblood_gecko.h` resides in a directory
     whose `moz.build` adds `/third_party/fireblood_gecko/include` to
     `LOCAL_INCLUDES` (required since Gecko does not add it globally).
  10. Every `LOCAL_INCLUDES += [...]` list containing `fireblood_gecko/include`
      is sorted case-insensitively (`key=lambda s: s.lower()`), matching
      Gecko's `mozbuild.util.UnsortedError` check during `./mach configure`.

Works in shallow clones and CI (walks `engine/` directly with zero git history
requirements). Exits non-zero if any violation is detected.
"""

from __future__ import annotations

import argparse
import ast
import os
import re
import sys

CPP_EXTS = (".cpp", ".cc", ".h", ".hh", ".hpp", ".mm")
SKIP_DIRS = {"third_party", ".claude", ".git", "__pycache__"}
HEADER_REL = os.path.join(
    "engine", "third_party", "fireblood_gecko", "include", "fireblood_gecko.h"
)

STRING_RE = re.compile(r'"(?:\\.|[^"\\])*"')
DECL_FB_RE = re.compile(r"\b(fb_[a-zA-Z0-9_]+)\s*\(")
VOID_FB_RE = re.compile(r"\(\s*void\s*\)\s*(fb_[a-zA-Z0-9_]+)")
HOST_PATH_RE = re.compile(r"(/home/[A-Za-z0-9_.-]+|/nix/store/)")
TMP_PATH_RE = re.compile(r"/tmp/[A-Za-z0-9_.-]+")
PP_RE = re.compile(r"#\s*(if|ifdef|ifndef|elif|elifdef|elifndef|else|endif)\b(.*)")
FINAL_LIB_RE = re.compile(r'FINAL_LIBRARY\s*=\s*["\']([^"\']+)["\']')
FIREBLOOD_UNIT_RE = re.compile(r"^Fireblood.*\.(cpp|cc)$")
LOCAL_INCLUDES_BLOCK_RE = re.compile(r"LOCAL_INCLUDES\s*\+=\s*\[([^\]]*)\]", re.DOTALL)

# Match genuine local C++ helper definitions (e.g. `static bool fb_helper(...) {`)
# without falsely matching control-flow calls such as `if (fb_export(...)) {` or
# `switch (fb_export(...)) {`. Declared C-ABI exports are also always excluded
# from `local_defs` below.
LOCAL_FUNC_DEF_RE = re.compile(
    r"(?m)^[ \t]*(?:(?:static|inline|constexpr|consteval|MOZ_ALWAYS_INLINE|template\s*<[^>]*>)[ \t]+)*"
    r"(?!(?:if|else|for|while|switch|return|catch|case|do|try)\b)"
    r"(?:[\w:*&<>]+[ \t]+)+(fb_[a-zA-Z0-9_]+)\s*\([^;{}]*\)\s*(?:const\s*)?(?:noexcept\s*)?\{"
)


def strip_comments_preserve_lines(text: str) -> str:
    """String-aware C/C++ comment stripper preserving exact line numbers."""
    out: list[str] = []
    i = 0
    n = len(text)
    while i < n:
        c = text[i]
        # C++ raw string literal: R"delim(...)delim"
        if c == "R" and i + 1 < n and text[i + 1] == '"':
            if i == 0 or not (text[i - 1].isalnum() or text[i - 1] == "_"):
                end_delim = text.find("(", i + 2)
                if end_delim != -1:
                    delim = text[i + 2 : end_delim]
                    if "\n" not in delim and " " not in delim and "\t" not in delim and len(delim) <= 16:
                        close_tok = ")" + delim + '"'
                        end_raw = text.find(close_tok, end_delim + 1)
                        if end_raw != -1:
                            end_idx = end_raw + len(close_tok)
                            out.append(text[i:end_idx])
                            i = end_idx
                            continue
        # Normal string or char literal (never strip /* or // inside quotes)
        if c == '"' or c == "'":
            quote = c
            out.append(c)
            i += 1
            while i < n:
                ch = text[i]
                out.append(ch)
                if ch == "\\" and i + 1 < n:
                    i += 1
                    out.append(text[i])
                elif ch == quote:
                    i += 1
                    break
                i += 1
            continue
        # Line comment
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            i += 2
            while i < n and text[i] != "\n":
                i += 1
            continue
        # Block comment (preserve newlines)
        if c == "/" and i + 1 < n and text[i + 1] == "*":
            i += 2
            while i + 1 < n and not (text[i] == "*" and text[i + 1] == "/"):
                if text[i] == "\n":
                    out.append("\n")
                i += 1
            if i + 1 < n:
                i += 2
            else:
                i = n
            continue
        out.append(c)
        i += 1
    return "".join(out)


def parse_header_exports(header_path: str) -> tuple[set[str], list[str]]:
    if not os.path.isfile(header_path):
        raise SystemExit(f"error: Fireblood header not found: {header_path}")
    raw = open(header_path, "r", encoding="utf-8", errors="replace").read()
    clean = strip_comments_preserve_lines(raw)
    counts: dict[str, int] = {}
    for m in DECL_FB_RE.finditer(clean):
        name = m.group(1)
        # Skip C preprocessor macro uses inside the header (e.g. #define/#ifdef).
        line_start = clean.rfind("\n", 0, m.start()) + 1
        prefix = clean[line_start : m.start()].lstrip()
        if prefix.startswith("#"):
            continue
        counts[name] = counts.get(name, 0) + 1
    dups = sorted(f"{k} (x{v})" for k, v in counts.items() if v > 1)
    return set(counts), dups


def find_mozbuild_final_library(engine_root: str, file_path: str) -> tuple[list[str], str | None]:
    cur = os.path.dirname(file_path)
    while cur.startswith(engine_root):
        mb = os.path.join(cur, "moz.build")
        if os.path.isfile(mb):
            txt = open(mb, "r", encoding="utf-8", errors="replace").read()
            libs = FINAL_LIB_RE.findall(txt)
            if libs:
                return libs, os.path.relpath(mb, os.path.dirname(engine_root))
            if cur == engine_root:
                return [], os.path.relpath(mb, os.path.dirname(engine_root))
            return ["<NONE_IN_LOCAL_MOZBUILD>"], os.path.relpath(mb, os.path.dirname(engine_root))
        if cur == engine_root:
            break
        cur = os.path.dirname(cur)
    return ["<NO_MOZBUILD>"], None


def check_unsorted_local_includes(mozbuild_path: str, rel_path: str) -> list[str]:
    """Return error strings if any literal LOCAL_INCLUDES block with Fireblood is unsorted."""
    txt = open(mozbuild_path, "r", encoding="utf-8", errors="replace").read()
    if "fireblood_gecko/include" not in txt:
        return []
    errs: list[str] = []
    for m in LOCAL_INCLUDES_BLOCK_RE.finditer(txt):
        body = m.group(1)
        if "fireblood_gecko/include" not in body:
            continue
        items: list[str] = []
        ok = True
        for ln in body.splitlines():
            s = ln.strip()
            if not s or s.startswith("#"):
                continue
            no_c = re.sub(r"#.*$", "", s).strip().rstrip(",").strip()
            if not no_c:
                continue
            try:
                val = ast.literal_eval(no_c)
            except Exception:
                ok = False
                break
            if isinstance(val, str):
                items.append(val)
            else:
                ok = False
                break
        if ok and items != sorted(items, key=lambda x: x.lower()):
            errs.append(f"{rel_path}: LOCAL_INCLUDES not sorted case-insensitively ({items})")
    return errs


def is_fireblood_unit_gated(file_path: str) -> bool:
    mb = os.path.join(os.path.dirname(file_path), "moz.build")
    if not os.path.isfile(mb):
        return False
    bn = os.path.basename(file_path)
    lines = open(mb, "r", encoding="utf-8", errors="replace").read().splitlines()
    # Track indentation-scoped `if CONFIG["MOZ_FIREBLOOD_GECKO"]:` blocks.
    guard_indent: int | None = None
    for ln in lines:
        stripped = ln.strip()
        if not stripped or stripped.startswith("#"):
            continue
        indent = len(ln) - len(ln.lstrip())
        if guard_indent is not None and indent <= guard_indent:
            guard_indent = None
        if re.match(r'^if\s+.*MOZ_FIREBLOOD_GECKO', stripped):
            guard_indent = indent
            continue
        if guard_indent is not None and bn in stripped:
            return True
    return False


def audit_repo(repo_root: str, octopus_header: str | None = None) -> int:
    engine_root = os.path.join(repo_root, "engine")
    if not os.path.isdir(engine_root):
        print(f"error: engine directory not found: {engine_root}", file=sys.stderr)
        return 1

    header_path = os.path.join(repo_root, HEADER_REL)
    declared_exports, dup_decls = parse_header_exports(header_path)
    if not declared_exports:
        print(f"error: no fb_* exports parsed from {HEADER_REL}", file=sys.stderr)
        return 1

    hooked_files: list[str] = []
    total_calls = 0
    used_exports: set[str] = set()

    violations: dict[str, list[str]] = {
        "void_fb": [],
        "unbalanced_if": [],
        "host_path": [],
        "unguarded_fb_call": [],
        "non_xul_missing_impl_libxul": [],
        "undeclared_fb_export": [],
        "ungated_fireblood_unit": [],
        "duplicate_header_decl": dup_decls,
        "header_parity_mismatch": [],
        "missing_local_include": [],
        "unsorted_local_includes": [],
    }
    checked_mozbuilds: set[str] = set()
    if octopus_header is not None:
        if not os.path.isfile(octopus_header):
            violations["header_parity_mismatch"].append(
                f"octopus header not found: {octopus_header}"
            )
        elif open(header_path, "rb").read() != open(octopus_header, "rb").read():
            violations["header_parity_mismatch"].append(
                f"{HEADER_REL} differs byte-for-byte from {octopus_header}"
            )

    for dirpath, dirnames, filenames in os.walk(engine_root):
        dirnames[:] = sorted(
            d for d in dirnames if d not in SKIP_DIRS and not d.startswith("obj-")
        )
        for fn in sorted(filenames):
            if not fn.endswith(CPP_EXTS):
                continue
            full = os.path.join(dirpath, fn)
            rel = os.path.relpath(full, repo_root)
            try:
                raw = open(full, "r", encoding="utf-8", errors="replace").read()
            except OSError:
                continue

            is_fb_unit = bool(FIREBLOOD_UNIT_RE.match(fn))
            has_macro = "MOZ_FIREBLOOD_GECKO" in raw
            if not has_macro and not is_fb_unit:
                # Only inspect other files if they actually reference a declared export.
                if "fb_" not in raw:
                    continue
                clean_probe = strip_comments_preserve_lines(raw)
                if not any(m.group(1) in declared_exports for m in DECL_FB_RE.finditer(clean_probe)):
                    continue

            hooked_files.append(rel)
            if is_fb_unit and not is_fireblood_unit_gated(full):
                violations["ungated_fireblood_unit"].append(rel)

            clean = strip_comments_preserve_lines(raw)
            clean_lines = clean.splitlines()
            raw_lines = raw.splitlines()
            local_defs = set(LOCAL_FUNC_DEF_RE.findall(clean)) - declared_exports

            if re.search(r'#\s*include\s*"fireblood_gecko\.h"', clean):
                cur = dirpath
                local_mb = os.path.join(cur, "moz.build")
                while not os.path.isfile(local_mb) and cur != engine_root and cur.startswith(engine_root):
                    cur = os.path.dirname(cur)
                    local_mb = os.path.join(cur, "moz.build")
                has_inc = os.path.isfile(local_mb) and (
                    "fireblood_gecko/include"
                    in open(local_mb, "r", encoding="utf-8", errors="replace").read()
                )
                if not has_inc:
                    violations["missing_local_include"].append(
                        f"{rel}: missing LOCAL_INCLUDES += [\"/third_party/fireblood_gecko/include\"] in {os.path.relpath(local_mb, repo_root)}"
                    )
                elif local_mb not in checked_mozbuilds:
                    checked_mozbuilds.add(local_mb)
                    violations["unsorted_local_includes"].extend(
                        check_unsorted_local_includes(
                            local_mb, os.path.relpath(local_mb, repo_root)
                        )
                    )

            # 1. Host paths across raw lines (code + comments).
            for i, ln in enumerate(raw_lines, 1):
                if HOST_PATH_RE.search(ln):
                    violations["host_path"].append(f"{rel}:{i}: {ln.strip()[:100]}")

            # 2. Check #if/#endif balance and track active condition stack.
            fin_libs, mb_rel = find_mozbuild_final_library(engine_root, full)
            is_xul = fin_libs == ["xul"]
            depth = 0
            neg = False
            stack: list[str] = []

            for i, ln in enumerate(clean_lines, 1):
                s = ln.lstrip()
                if s.startswith("#"):
                    m = PP_RE.match(s)
                    if m:
                        kw, rest = m.group(1), m.group(2).strip()
                        if kw in ("if", "ifdef", "ifndef"):
                            depth += 1
                            stack.append(f"{kw} {rest}")
                        elif kw in ("elif", "elifdef", "elifndef"):
                            if stack:
                                stack[-1] = f"{kw} {rest}"
                        elif kw == "else":
                            if stack:
                                stack[-1] = f"ELSE_OF({stack[-1]})"
                        elif kw == "endif":
                            depth -= 1
                            if depth < 0:
                                neg = True
                            if stack:
                                stack.pop()
                    continue

                code_no_str = STRING_RE.sub('""', ln)
                if VOID_FB_RE.search(code_no_str):
                    violations["void_fb"].append(f"{rel}:{i}: {ln.strip()[:100]}")

                cond_str = " && ".join(stack)
                has_moz_fb = "MOZ_FIREBLOOD_GECKO" in cond_str and not (
                    "ELSE_OF(ifdef MOZ_FIREBLOOD_GECKO)" in cond_str
                    or "ifndef MOZ_FIREBLOOD_GECKO" in cond_str
                )
                has_impl_libxul = "IMPL_LIBXUL" in cond_str
                if (has_moz_fb or is_fb_unit) and TMP_PATH_RE.search(ln):
                    violations["host_path"].append(f"{rel}:{i}: {ln.strip()[:100]}")

                matches = list(DECL_FB_RE.finditer(code_no_str))
                if not matches:
                    continue

                for m in matches:
                    name = m.group(1)
                    # Skip local helper definitions or C++ declarations of local helpers.
                    if name in local_defs:
                        continue
                    # Ignore non-Fireblood Gecko identifiers outside Fireblood guards/units.
                    if not (has_moz_fb or is_fb_unit) and name not in declared_exports:
                        continue
                    total_calls += 1
                    used_exports.add(name)
                    if name not in declared_exports:
                        violations["undeclared_fb_export"].append(
                            f"{rel}:{i}: {name} not declared in {HEADER_REL}"
                        )
                    if not has_moz_fb and not is_fb_unit:
                        violations["unguarded_fb_call"].append(
                            f"{rel}:{i}: {name} (guard={cond_str[:80]})"
                        )
                    if not is_xul and not has_impl_libxul:
                        violations["non_xul_missing_impl_libxul"].append(
                            f"{rel}:{i}: {name} (FINAL_LIBRARY={fin_libs}, moz.build={mb_rel})"
                        )

            if depth != 0 or neg:
                violations["unbalanced_if"].append(f"{rel}: depth={depth} neg={neg}")

    print(
        f"GARGO hook audit: {len(declared_exports)} declared exports | "
        f"{len(hooked_files)} hooked engine files | "
        f"{len(used_exports)} unique wired exports | "
        f"{total_calls} active fb_* call sites"
    )
    total_violations = 0
    for kind, items in violations.items():
        print(f"  [{kind}] {len(items)}")
        for item in items[:25]:
            print(f"    - {item}")
        if len(items) > 25:
            print(f"    ... and {len(items) - 25} more")
        total_violations += len(items)

    if total_violations > 0:
        print(f"FAIL: {total_violations} violation(s) found.", file=sys.stderr)
        return 1
    print("PASS: 0 violations.")
    return 0


def run_self_test() -> int:
    """Verify audit_gargo_hooks catches control-flow fb_* calls without false skips."""
    import tempfile

    def _run_case(
        name: str,
        src: str,
        moz_build: str = 'FINAL_LIBRARY = "xul"\nLOCAL_INCLUDES += ["/third_party/fireblood_gecko/include"]\n',
        filename: str = "widget/TestUnit.cpp",
        expect_rc: int = 0,
        expect_substr: str = "",
    ) -> list[str]:
        import io
        from contextlib import redirect_stderr, redirect_stdout

        with tempfile.TemporaryDirectory() as td:
            hdr_dir = os.path.join(td, "engine", "third_party", "fireblood_gecko", "include")
            os.makedirs(hdr_dir, exist_ok=True)
            with open(os.path.join(hdr_dir, "fireblood_gecko.h"), "w", encoding="utf-8") as f:
                f.write("int32_t fb_declared(void);\n")
            src_path = os.path.join(td, "engine", filename)
            os.makedirs(os.path.dirname(src_path), exist_ok=True)
            with open(src_path, "w", encoding="utf-8") as f:
                f.write(src)
            mb_path = os.path.join(os.path.dirname(src_path), "moz.build")
            with open(mb_path, "w", encoding="utf-8") as f:
                f.write(moz_build)
            out_buf = io.StringIO()
            err_buf = io.StringIO()
            with redirect_stdout(out_buf), redirect_stderr(err_buf):
                rc = audit_repo(td)
            combined = out_buf.getvalue() + err_buf.getvalue()
            errs: list[str] = []
            if rc != expect_rc:
                errs.append(f"{name}: expected rc={expect_rc}, got {rc}\n{combined}")
            if expect_substr and expect_substr not in combined:
                errs.append(f"{name}: missing {expect_substr!r} in output:\n{combined}")
            return errs

    failures: list[str] = []
    # 1. Guarded if (fb_declared()) { must PASS and be counted (1 unique / 1 call).
    failures += _run_case(
        "guarded_if",
        '#include "fireblood_gecko.h"\nvoid f() {\n#ifdef MOZ_FIREBLOOD_GECKO\n  if (fb_declared()) {\n  }\n#endif\n}\n',
        expect_rc=0,
        expect_substr="1 unique wired exports | 1 active fb_* call sites",
    )
    # 2. Guarded switch (fb_declared()) { must PASS and be counted (1 unique / 1 call).
    failures += _run_case(
        "guarded_switch",
        '#include "fireblood_gecko.h"\nvoid f() {\n#ifdef MOZ_FIREBLOOD_GECKO\n  switch (fb_declared()) {\n  default: break;\n  }\n#endif\n}\n',
        expect_rc=0,
        expect_substr="1 unique wired exports | 1 active fb_* call sites",
    )
    # 3. Unguarded if (fb_declared()) { must FAIL with unguarded_fb_call.
    failures += _run_case(
        "unguarded_if",
        '#include "fireblood_gecko.h"\nvoid f() {\n  if (fb_declared()) {\n  }\n}\n',
        expect_rc=1,
        expect_substr="[unguarded_fb_call] 1",
    )
    # 4. Unguarded switch (fb_declared()) { must FAIL with unguarded_fb_call.
    failures += _run_case(
        "unguarded_switch",
        '#include "fireblood_gecko.h"\nvoid f() {\n  switch (fb_declared()) {\n  default: break;\n  }\n}\n',
        expect_rc=1,
        expect_substr="[unguarded_fb_call] 1",
    )
    # 5. Guarded undeclared if (fb_unknown()) { must FAIL with undeclared_fb_export.
    failures += _run_case(
        "undeclared_if",
        '#include "fireblood_gecko.h"\nvoid f() {\n#ifdef MOZ_FIREBLOOD_GECKO\n  if (fb_unknown()) {\n  }\n#endif\n}\n',
        expect_rc=1,
        expect_substr="[undeclared_fb_export] 1",
    )
    # 6. Non-xul guarded if (fb_declared()) { without IMPL_LIBXUL must FAIL.
    failures += _run_case(
        "non_xul_if",
        '#include "fireblood_gecko.h"\nvoid f() {\n#ifdef MOZ_FIREBLOOD_GECKO\n  if (fb_declared()) {\n  }\n#endif\n}\n',
        moz_build='FINAL_LIBRARY = "other"\nLOCAL_INCLUDES += ["/third_party/fireblood_gecko/include"]\n',
        expect_rc=1,
        expect_substr="[non_xul_missing_impl_libxul] 1",
    )
    # 7. Genuine local C++ helper inside Fireblood*.cpp must still be ignored.
    failures += _run_case(
        "local_helper_def",
        'static bool fb_local_helper(int x) {\n  return x > 0;\n}\nint g() { return fb_local_helper(1); }\n',
        moz_build='if CONFIG["MOZ_FIREBLOOD_GECKO"]:\n  UNIFIED_SOURCES += ["FirebloodLocal.cpp"]\nFINAL_LIBRARY = "xul"\n',
        filename="widget/FirebloodLocal.cpp",
        expect_rc=0,
        expect_substr="0 unique wired exports | 0 active fb_* call sites",
    )
    # 8. Unsorted LOCAL_INCLUDES containing fireblood_gecko/include must FAIL.
    failures += _run_case(
        "unsorted_local_includes",
        '#include "fireblood_gecko.h"\nvoid f() {\n#ifdef MOZ_FIREBLOOD_GECKO\n  if (fb_declared()) {\n  }\n#endif\n}\n',
        moz_build='FINAL_LIBRARY = "xul"\nLOCAL_INCLUDES += [\n    "/third_party/fireblood_gecko/include",\n    "/dom/base",\n]\n',
        expect_rc=1,
        expect_substr="[unsorted_local_includes] 1",
    )
    if failures:
        for msg in failures:
            print(f"SELF-TEST FAIL: {msg}", file=sys.stderr)
        return 1
    print("SELF-TEST PASS: 8/8 cases.")
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument(
        "--root",
        default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))),
        help="Path to the gargo repository root",
    )
    ap.add_argument(
        "--octopus-header",
        default=None,
        help="Optional path to octopus/include/fireblood_gecko.h to verify byte-identical parity",
    )
    ap.add_argument(
        "--self-test",
        action="store_true",
        help="Run built-in regression self-tests and exit",
    )
    args = ap.parse_args()
    if args.self_test:
        return run_self_test()
    return audit_repo(os.path.abspath(args.root), octopus_header=args.octopus_header)


if __name__ == "__main__":
    raise SystemExit(main())

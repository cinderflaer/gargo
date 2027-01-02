SHELL := /usr/bin/env bash
ENGINE := $(CURDIR)/engine
MOZCONFIG := $(CURDIR)/config/mozconfig.gargo
OBJDIR := $(ENGINE)/obj-gargo
JOBS ?= 8
PGO_SECONDS ?= 60
LLVM_PROFDATA ?=
VER ?= 0.2.4

.PHONY: help configure build package pgo-build pgo-clean audit-hooks mach-help

help:
	@echo "GARGO targets:"
	@echo "  make configure   Configure Gecko 164 inside engine/ (uses config/mozconfig.gargo)"
	@echo "  make build       Compile GARGO (JOBS=$(JOBS))"
	@echo "  make package     Package engine/obj-gargo/dist/gargo-$(VER)-linux-x86_64.tar.xz"
	@echo "  make pgo-build   2-pass offline LLVM PGO build + package (JOBS=$(JOBS), PGO_SECONDS=$(PGO_SECONDS))"
	@echo "  make pgo-clean   Remove engine/obj-gargo-pgo-data"
	@echo "  make audit-hooks Verify all Pure-Blood C++ engine hooks (zero mach build)"
	@echo "  make mach-help   Run engine/mach --help"

audit-hooks:
	python3 $(CURDIR)/config/audit_gargo_hooks.py

pgo-clean:
	rm -rf $(CURDIR)/engine/obj-gargo-pgo-data

configure:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach configure

build:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach build -j $(JOBS)

package:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach package
	@if [ -f "$(OBJDIR)/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" ]; then \
	  cp -f "$(OBJDIR)/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" \
	        "$(OBJDIR)/dist/gargo-$(VER)-linux-x86_64.tar.xz"; \
	fi

pgo-build:
	@set -euo pipefail; \
	PROFDATA="$(LLVM_PROFDATA)"; \
	if [ -z "$$PROFDATA" ]; then \
	  for cand in llvm-profdata llvm-profdata-20 llvm-profdata-19 llvm-profdata-18; do \
	    if command -v "$$cand" >/dev/null 2>&1; then PROFDATA="$$cand"; break; fi; \
	  done; \
	fi; \
	if [ -z "$$PROFDATA" ] || ! command -v "$$PROFDATA" >/dev/null 2>&1; then \
	  echo "error: llvm-profdata not found (set LLVM_PROFDATA=llvm-profdata-20 or install llvm)" >&2; \
	  exit 1; \
	fi; \
	echo "=== Using profdata tool: $$PROFDATA ==="; \
	PROFDIR="$(CURDIR)/engine/obj-gargo-pgo-data"; \
	rm -rf "$$PROFDIR" && mkdir -p "$$PROFDIR"; \
	echo "=== PGO Pass 1/2: Instrumented build ==="; \
	(cd $(ENGINE) && MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-gen ./mach configure); \
	(cd $(ENGINE) && MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-gen ./mach build -j $(JOBS)); \
	echo "=== PGO Training (offline corpus) ==="; \
	python3 $(CURDIR)/config/pgo-corpus/train.py \
	  --firefox $(OBJDIR)/dist/bin/firefox \
	  --corpus $(CURDIR)/config/pgo-corpus \
	  --profdir "$$PROFDIR" \
	  --seconds $(PGO_SECONDS); \
	"$$PROFDATA" merge -o "$$PROFDIR/merged.profdata" "$$PROFDIR"/*.profraw; \
	test -s "$$PROFDIR/merged.profdata" || { echo "error: merged.profdata is missing or empty" >&2; exit 1; }; \
	echo "=== PGO Pass 2/2: Optimized build ==="; \
	(cd $(ENGINE) && PGO_PROFILE_PATH="$$PROFDIR/merged.profdata" MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-use ./mach configure); \
	(cd $(ENGINE) && PGO_PROFILE_PATH="$$PROFDIR/merged.profdata" MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-use ./mach build -j $(JOBS)); \
	(cd $(ENGINE) && PGO_PROFILE_PATH="$$PROFDIR/merged.profdata" MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-use ./mach package); \
	if [ -f "$(OBJDIR)/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" ]; then \
	  cp -f "$(OBJDIR)/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" \
	        "$(OBJDIR)/dist/gargo-$(VER)-linux-x86_64.tar.xz"; \
	fi

mach-help:
	cd $(ENGINE) && ./mach --help

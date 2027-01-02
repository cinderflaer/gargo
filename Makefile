SHELL := /usr/bin/env bash
ENGINE := $(CURDIR)/engine
MOZCONFIG := $(CURDIR)/config/mozconfig.gargo
JOBS ?= 8
VER ?= 0.2.4

.PHONY: help configure build package pgo-build mach-help

help:
	@echo "GARGO targets:"
	@echo "  make configure   Configure Gecko 164 inside engine/ (uses config/mozconfig.gargo)"
	@echo "  make build       Compile GARGO (JOBS=$(JOBS))"
	@echo "  make package     Package engine/obj-gargo/dist/gargo-$(VER)-linux-x86_64.tar.xz"
	@echo "  make pgo-build   2-pass offline LLVM PGO build + package (JOBS=$(JOBS))"
	@echo "  make mach-help   Run engine/mach --help"

configure:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach configure

build:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach build -j $(JOBS)

package:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach package
	@if [ -f "$(ENGINE)/obj-gargoyle/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" ]; then \
	  cp -f "$(ENGINE)/obj-gargoyle/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" \
	        "$(ENGINE)/obj-gargoyle/dist/gargo-$(VER)-linux-x86_64.tar.xz"; \
	fi

pgo-build:
	@set -euo pipefail; \
	PROFDIR="$(CURDIR)/engine/obj-gargoyle-pgo-data"; \
	rm -rf "$$PROFDIR" && mkdir -p "$$PROFDIR"; \
	echo "=== PGO Pass 1/2: Instrumented build ==="; \
	(cd $(ENGINE) && MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-gen ./mach configure); \
	(cd $(ENGINE) && MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-gen ./mach build -j $(JOBS)); \
	echo "=== PGO Training (offline corpus) ==="; \
	python3 $(CURDIR)/config/pgo-corpus/train.py \
	  --firefox $(ENGINE)/obj-gargoyle/dist/bin/firefox \
	  --corpus $(CURDIR)/config/pgo-corpus \
	  --profdir "$$PROFDIR" \
	  --seconds 20; \
	llvm-profdata merge -o "$$PROFDIR/merged.profdata" "$$PROFDIR"/*.profraw; \
	echo "=== PGO Pass 2/2: Optimized build ==="; \
	(cd $(ENGINE) && PGO_PROFILE_PATH="$$PROFDIR/merged.profdata" MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-use ./mach configure); \
	(cd $(ENGINE) && PGO_PROFILE_PATH="$$PROFDIR/merged.profdata" MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-use ./mach build -j $(JOBS)); \
	(cd $(ENGINE) && PGO_PROFILE_PATH="$$PROFDIR/merged.profdata" MOZCONFIG=$(CURDIR)/config/mozconfig.gargo-pgo-use ./mach package); \
	if [ -f "$(ENGINE)/obj-gargoyle/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" ]; then \
	  cp -f "$(ENGINE)/obj-gargoyle/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz" \
	        "$(ENGINE)/obj-gargoyle/dist/gargo-$(VER)-linux-x86_64.tar.xz"; \
	fi

mach-help:
	cd $(ENGINE) && ./mach --help

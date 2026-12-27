SHELL := /usr/bin/env bash
ENGINE := $(CURDIR)/engine
MOZCONFIG := $(CURDIR)/config/mozconfig.gargoyle
JOBS ?= 8

.PHONY: help configure build package mach-help

help:
	@echo "Gargoyle targets:"
	@echo "  make configure   Configure Gecko 164 inside engine/ (uses config/mozconfig.gargoyle)"
	@echo "  make build       Compile Gargoyle (JOBS=$(JOBS))"
	@echo "  make package     Package engine/obj-gargoyle/dist/firefox-164.0a1.en-US.linux-x86_64.tar.xz"
	@echo "  make mach-help   Run engine/mach --help"

configure:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach configure

build:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach build -j $(JOBS)

package:
	cd $(ENGINE) && MOZCONFIG=$(MOZCONFIG) ./mach package

mach-help:
	cd $(ENGINE) && ./mach --help

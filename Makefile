# Build NFF Adventures.
# make / make live   copies into Skyrim Data (quit Skyrim first)
# make package       writes dist/NFFAdventures-<version>.zip
SHELL := bash
.SHELLFLAGS := -eu -o pipefail -c
.PHONY: all live package test uninstall-live esp

all: live

live:
	bash build.sh live

package:
	bash build.sh package

test:
	bash build.sh test

esp:
	bash build.sh esp

uninstall-live:
	bash build.sh uninstall-live

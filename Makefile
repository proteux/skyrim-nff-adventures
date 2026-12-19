# Build NFF Adventures.
# make / make live   copies into Skyrim Data (quit Skyrim first)
# make package       writes dist/NFFAdventures-<version>.zip
# make sera-face     stages Sera's CK FaceGen export from Data into data/
SHELL := bash
.SHELLFLAGS := -eu -o pipefail -c
.PHONY: all live package test uninstall-live esp sera-face

all: live

live:
	bash build.sh live

package:
	bash build.sh package

test:
	bash build.sh test

esp:
	bash build.sh esp

sera-face:
	bash build.sh sera-face

uninstall-live:
	bash build.sh uninstall-live

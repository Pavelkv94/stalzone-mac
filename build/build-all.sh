#!/bin/zsh
# Build every file we ship, from source. See docs/BUILD.md for the tools it needs.
set -euo pipefail
here=${0:A:h}
"$here/wine.sh"
"$here/mesa.sh"
"$here/kosmickrisp.sh"
print "==> all built. Pack them with: build/package.sh <version>"

#!/bin/bash
# Builds a standalone Button Designer.app that runs without Qt installed, using
# macdeployqt to copy the Qt frameworks and plug-ins into the bundle.
#
#   scripts/make-app.sh            -> dist/Button Designer.app
#   scripts/make-app.sh --dmg      -> also dist/Button Designer.dmg
#
# Needs Qt 6 (Homebrew: brew install qt) and CMake.
set -euo pipefail
cd "$(dirname "$0")/.."

QT_PREFIX="${QT_PREFIX:-$(brew --prefix qt 2>/dev/null || true)}"
if [ -z "$QT_PREFIX" ] || [ ! -x "$QT_PREFIX/bin/macdeployqt" ]; then
    echo "Cannot find macdeployqt. Install Qt with 'brew install qt' or set QT_PREFIX." >&2
    exit 1
fi

cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_PREFIX"
cmake --build build-release --parallel

rm -rf dist
mkdir -p dist
cp -R build-release/ButtonDesigner.app "dist/Button Designer.app"
"$QT_PREFIX/bin/macdeployqt" "dist/Button Designer.app" -always-overwrite

# Ad-hoc signature so macOS will open it on this Mac (it is not notarised for sharing).
codesign --force --deep --sign - "dist/Button Designer.app"
echo "Built dist/Button Designer.app"

if [ "${1:-}" = "--dmg" ]; then
    hdiutil create -volname "Button Designer" -srcfolder "dist/Button Designer.app" -ov -format UDZO \
        "dist/Button Designer.dmg"
    echo "Built dist/Button Designer.dmg"
fi

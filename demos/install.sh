#!/usr/bin/env bash
# Install the demo apps in demos/ into a Basecamp --user-dir, the way lgpm does
# (content hashes included). Needs node and LGX_CLI (the lgx CLI).
#
# Usage: demos/install.sh <user-dir> [app ...]     (default: every app here)
set -euo pipefail
USER_DIR="${1:?usage: install.sh <user-dir> [app ...]}"; shift || true
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL="$HERE/../tests/fixtures/install-fixture.mjs"
WORK="$(mktemp -d)"; trap 'rm -rf "$WORK"' EXIT
apps=("$@"); [ ${#apps[@]} -gt 0 ] || apps=($(cd "$HERE" && ls -d */ | tr -d /))
for app in "${apps[@]}"; do
    src="$WORK/$app"; mkdir -p "$src"
    cp "$HERE/$app/metadata.json" "$HERE/$app/Main.qml" "$src/"
    # manifest.json is what the package manager lists; metadata.json is what the
    # intent registry reads `uses` from. Both are needed.
    python3 - "$HERE/$app/metadata.json" > "$src/manifest.json" <<'PY'
import json, sys
m = json.load(open(sys.argv[1]))
print(json.dumps({"author": "", "category": m.get("category", "demo"), "dependencies": [],
                  "description": m.get("description", ""), "display_name": m.get("display_name", m["name"]),
                  "icon": "", "main": {}, "manifestVersion": "0.3.0", "name": m["name"],
                  "type": "ui_qml", "version": m.get("version", "0.1.0"), "view": m.get("view", "Main.qml")}, indent=2))
PY
    node "$INSTALL" "$USER_DIR" "$src" >/dev/null
    echo "installed $app -> $USER_DIR/plugins/$app"
done

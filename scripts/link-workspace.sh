#!/bin/sh
# The layout: ~/nachmi is the workspace (work/, original-firmware/, notes, logs from the car: nothing of it in git)
# and this repo sits in ~/nachmi/git/nachmi (aasdk and libimxvpuapi are its submodules). This makes the links in ~/nachmi
# to this repo's folders, so every path in the scripts and docs (~/nachmi/env.sh, ~/nachmi/newhmi/...) is there.
# Run once after cloning; safe to run again. Never replaces a real file or folder.
set -e
R=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(dirname "$(dirname "$R")")
[ "$R" = "$W/git/nachmi" ] || { echo "expected this repo at <workspace>/git/nachmi, it is at $R"; exit 1; }
link() {  # link <path under the workspace>
    [ -L "$W/$1" ] && rm "$W/$1"
    [ -e "$W/$1" ] && { echo "kept (not a link): $W/$1"; return; }
    mkdir -p "$(dirname "$W/$1")"
    ln -s "$R/$1" "$W/$1"
}
for p in AGENTS.md CLAUDE.md README.md env.sh how-to-interact-with-unit.md bootstart docs newhmi openauto scripts \
         tools-src car-controls/signal-ids.txt notes/qmlrun-build.md notes/qt55-host-build.md; do
    link "$p"
done
mkdir -p "$W/work"
ls -l "$W" | grep -- '->'

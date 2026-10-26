#!/bin/sh
# Build the pinned host verifier dependency; no console SDK changes.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/../../.." && pwd)
source_dir="$root/build/libkqueue-source"
build_dir="$root/build/libkqueue-build"
revision=46a3e130f88b0b0742575dcb01d77e336538024b
if [ ! -d "$source_dir/.git" ]; then
    git clone https://github.com/mheily/libkqueue.git "$source_dir"
    git -C "$source_dir" checkout --detach "$revision"
fi
[ "$(git -C "$source_dir" rev-parse HEAD)" = "$revision" ]
[ -z "$(git -C "$source_dir" status --porcelain)" ]
# Upstream tests link its shared target; the emulator links the static archive.
cmake -S "$source_dir" -B "$build_dir" -DENABLE_STATIC=ON -DENABLE_SHARED=ON \
    -DENABLE_TESTING=ON -DCMAKE_BUILD_TYPE=Release -DCMAKE_POSITION_INDEPENDENT_CODE=ON
cmake --build "$build_dir" -j4
ctest --test-dir "$build_dir" --output-on-failure --timeout 60

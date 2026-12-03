#!/bin/sh
set -eu

cd "$(dirname "$0")"
build_dir=$(mktemp -d "${TMPDIR:-/tmp}/tinyfs-tests.XXXXXX")
trap 'rm -rf "$build_dir"' EXIT
trap 'exit 1' HUP INT TERM

"${CC:-cc}" -std=c11 -Wall -Wextra -Wpedantic -Werror \
    diskSmokeTest.c libDisk.c -o "$build_dir/disk"
"$build_dir/disk"

if [ "$#" -eq 0 ]; then
    printf '%s\n' 'Building storage-only mode. Pass the open/close/seek source file to test the full API.'
    set -- -DTFS_DEMO_STORAGE_ONLY
fi

"${CC:-cc}" -std=c11 -Wall -Wextra -Wpedantic -Werror \
    tinyFSDemo.c libDisk.c tfs_setup.c tfs_storage.c "$@" -o "$build_dir/tinyfs"
"$build_dir/tinyfs"
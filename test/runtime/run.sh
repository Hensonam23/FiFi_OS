#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
. "$ROOT/scripts/find-runtime-library.sh"
# Enough output after an early match to fill a pipe buffer. An early awk exit
# used to terminate ldconfig with SIGPIPE and abort clean release builds.
ldconfig() {
    printf '%s\n' 'libavcodec.so.64 (libc6) => /lib32/libavcodec.so.64' \
        'libavcodec.so.64 (libc6,x86-64) => /usr/lib/libavcodec.so.64'
    awk 'BEGIN {for(i=0;i<100000;i++) print "libother.so.1 (libc6,x86-64) => /usr/lib/libother.so.1"}'
}
[[ "$(find_runtime_library libavcodec.so)" = /usr/lib/libavcodec.so.64 ]]
[[ -z "$(find_runtime_library libavformat.so)" ]]
ldconfig() { printf '%s\n' 'libavcodec.something (libc6,x86-64) => /wrong' 'libavcodec.so (libc6,x86-64) => /right'; }
[[ "$(find_runtime_library libavcodec.so)" = /right ]]
echo '[runtime-test] Large library caches and native SONAME lookup PASS'

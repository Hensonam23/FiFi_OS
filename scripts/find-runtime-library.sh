# Shared by the image builder and its large-library-cache regression test.
find_runtime_library() {
    # Consume the complete cache. Exiting awk on the first hit sends SIGPIPE
    # to ldconfig on larger hosts, aborting this build under pipefail (141).
    ldconfig -p 2>/dev/null | awk -v n="$1" '
        $1 == n || index($1, n ".") == 1 {
            if (!fallback) fallback = $NF
            if (index($0, "x86-64") && !native) native = $NF
        }
        END { if (native) print native; else if (fallback) print fallback }'
}

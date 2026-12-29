#!/bin/sh
set -eu
prefix=${1%/}
manifest=$2
cd "${DESTDIR:-}${prefix:-/}"

# Accept only the executable and private Morpheus files, even for custom install dirs.
set --
while IFS= read -r file || [ -n "$file" ]; do
    case "$file" in
        "$prefix"/*/parallel-translation|"$prefix"/*/parallel-translation/morpheus/*)
            set -- "$@" "${file#"$prefix"/}" ;;
        *) echo "Unexpected install path: $file" >&2; exit 1 ;;
    esac
done < "$manifest"

# Reject traversal and symlinks before deleting anything.
if [ "$(realpath -m --relative-to=. -- "$@" "$manifest")" != "$(printf '%s\n' "$@" "$manifest")" ]; then
    echo "Unsafe paths in $manifest" >&2
    exit 1
fi
rm -f -- "$@" "$manifest"
dirname -- "$@" "$manifest" | sort -u | while IFS= read -r dir; do
    case "$dir/" in
        */parallel-translation/*)
            while rmdir -- "$dir" 2>/dev/null && [ "${dir##*/}" != parallel-translation ]; do
                dir=${dir%/*}
            done ;;
    esac
done

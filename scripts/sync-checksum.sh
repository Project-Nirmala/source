#!/bin/sh
set -eu
check=0
if [ "${1:-}" = "-c" ]; then
    check=1
    shift
fi
index=${1:-ports/APPINDEX}
[ -f "$index" ] || { echo "sync-appindex: no such file: $index" >&2; exit 1; }
root=$(dirname "$index")
hash_of() {
    if command -v sha256sum >/dev/null 2>&1; then
        sha256sum < "$1" | cut -d' ' -f1
    elif command -v shasum >/dev/null 2>&1; then
        shasum -a 256 < "$1" | cut -d' ' -f1
    else
        sha256 < "$1" | cut -d' ' -f1
    fi
}
tmp=$index.tmp.$$
trap 'rm -f "$tmp"' EXIT
trap 'exit 1' HUP INT TERM
: > "$tmp"
changed=0
failed=0
while IFS= read -r line || [ -n "$line" ]; do
    name= path= old= rest=
    read -r name path old rest <<EOF
$line
EOF
    case $name in
        ''|'#'*) printf '%s\n' "$line" >> "$tmp"; continue ;;
    esac
    case $path in
        ''|*://*) printf '%s\n' "$line" >> "$tmp"; continue ;;
    esac
    if [ ! -f "$root/$path" ]; then
        echo "sync-appindex: $name: missing $root/$path" >&2
        printf '%s\n' "$line" >> "$tmp"
        failed=1
        continue
    fi
    new=$(hash_of "$root/$path")
    if [ "$new" = "$old" ]; then
        printf '%s\n' "$line" >> "$tmp"
    else
        echo "updated: $name"
        printf '%s %s %s%s\n' "$name" "$path" "$new" "${rest:+ $rest}" >> "$tmp"
        changed=$((changed + 1))
    fi
done < "$index"
if [ "$check" -eq 1 ]; then
    echo "$changed outdated"
    [ "$changed" -eq 0 ] && [ "$failed" -eq 0 ] || exit 1
    exit 0
fi
[ "$changed" -eq 0 ] || cat "$tmp" > "$index"
echo "$changed updated"
exit "$failed"

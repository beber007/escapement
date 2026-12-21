#!/bin/sh
# Copyright (c) 2026 Bertrand Hurst. Part of Escapement, distributed under the terms of
# LICENSE at the root of this repository.
#
# The number of a release's tag against the one Escapement.h gives (#202). release.yml
# names the files it builds after the tag; without this check a tag v0.2.0 set on a
# commit whose header still said "0.1.0" would give a source archive
# escapement-0.2.0-source.tar.gz whose Escapement.h says 0.1.0 (the images hold no
# number).
#
# - The header's four lines must agree: ESCAPEMENT_RELEASE is "MAJOR.MINOR.PATCH" of
#   the three numbers above it.
# - A tag vX.Y.Z must be the header's number.
# - A candidate's tag vX.Y.Z-rcN may differ from the header's number, which is only
#   said beside it: a candidate made at the freeze may come before the change of the
#   number (v0.2.0-rc1's source carries "0.1.0", step 10 of "Before a release" coming
#   after the freeze). Its header's four lines must still agree.
#
#   sh tools/check_release.sh TAG [HEADER]   HEADER Escapement/CORTEX-Mx/Escapement.h,
#                                            a relative path read from the repository's
#                                            root, not from the current directory
#   sh tools/check_release.sh --self-test    each case above, on headers made for it
set -eu

cd "$(dirname "$0")/.."

# The number the header gives, its four lines checked against each other.
header_release() {
    awk '
        $1 == "#define" && $2 == "ESCAPEMENT_RELEASE_MAJOR" { major = $3 }
        $1 == "#define" && $2 == "ESCAPEMENT_RELEASE_MINOR" { minor = $3 }
        $1 == "#define" && $2 == "ESCAPEMENT_RELEASE_PATCH" { patch = $3 }
        $1 == "#define" && $2 == "ESCAPEMENT_RELEASE"       { text = $3; gsub(/"/, "", text) }
        END {
            if (major == "" || minor == "" || patch == "" || text == "") {
                print FILENAME ": the four lines of ESCAPEMENT_RELEASE are not all there" > "/dev/stderr"
                exit 1
            }
            if (text != major "." minor "." patch) {
                print FILENAME ": ESCAPEMENT_RELEASE \"" text "\" is not " major "." minor "." patch \
                    " of the lines above it" > "/dev/stderr"
                exit 1
            }
            print text
        }' "$1"
}

check() {   # check TAG HEADER
    tag=$1 header=$2
    release=$(header_release "$header") || return 1
    if printf '%s\n' "$tag" | grep -Eq '^v[0-9]+\.[0-9]+\.[0-9]+$'; then
        if [ "${tag#v}" != "$release" ]; then
            echo "$tag: $header says \"$release\", not \"${tag#v}\"" >&2
            return 1
        fi
        echo "$tag: $header says \"$release\""
    elif printf '%s\n' "$tag" | grep -Eq '^v[0-9]+\.[0-9]+\.[0-9]+-rc[0-9]+$'; then
        version=${tag#v}
        if [ "${version%-rc*}" = "$release" ]; then
            echo "$tag: a candidate, $header says \"$release\""
        else
            echo "$tag: a candidate, $header says \"$release\", not \"${version%-rc*}\"; the release must agree"
        fi
    else
        echo "$tag: not a tag vX.Y.Z or vX.Y.Z-rcN" >&2
        return 1
    fi
}

self_test() {
    dir=$(mktemp -d)
    trap 'rm -rf "$dir"' EXIT
    failed=0
    make_header() {   # make_header NAME MAJOR MINOR PATCH TEXT
        {
            echo "#define ESCAPEMENT_RELEASE_MAJOR $2"
            echo "#define ESCAPEMENT_RELEASE_MINOR $3"
            echo "#define ESCAPEMENT_RELEASE_PATCH $4"
            echo "#define ESCAPEMENT_RELEASE       \"$5\""
        } > "$dir/$1"
    }
    expect() {   # expect taken|refused TAG HEADER
        if check "$2" "$dir/$3" > /dev/null 2>&1; then got=taken; else got=refused; fi
        if [ "$got" != "$1" ]; then
            echo "self-test: $2 with $3: $got, should be $1" >&2
            failed=1
        fi
    }
    make_header right 0 2 0 0.2.0
    make_header older 0 1 0 0.1.0
    make_header torn 0 2 0 0.1.0
    make_header ten 0 2 10 0.2.10
    head -3 "$dir/right" > "$dir/short"
    expect taken v0.2.0 right
    expect refused v0.2.0 older
    expect refused v0.2.1 right
    expect refused v0.2.0 torn
    expect refused v0.2.0 short
    expect taken v0.2.10 ten
    expect refused v0.2.1 ten
    expect taken v0.2.0-rc1 right
    expect taken v0.2.0-rc1 older
    expect refused v0.2.0-rc1 torn
    expect refused v0.2 right
    expect refused 0.2.0 right
    expect refused v0.2.0-beta right
    # The header of the tree, whatever its number: its four lines agree.
    check "v$(header_release Escapement/CORTEX-Mx/Escapement.h)" \
        Escapement/CORTEX-Mx/Escapement.h > /dev/null || failed=1
    [ "$failed" = 0 ] && echo "check_release.sh: self-test passed"
    return "$failed"
}

case "${1:-}" in
--self-test) self_test ;;
"" | -*) echo "usage: sh tools/check_release.sh TAG [HEADER] | --self-test" >&2; exit 2 ;;
*) check "$1" "${2:-Escapement/CORTEX-Mx/Escapement.h}" ;;
esac

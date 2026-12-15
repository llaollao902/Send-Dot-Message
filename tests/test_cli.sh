#!/bin/sh
set -eu

app=$1
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

expect_status() {
    expected=$1
    shift
    status=0
    "$app" "$@" >"$tmp/stdout" 2>"$tmp/stderr" || status=$?
    if [ "$status" -ne "$expected" ]; then
        cat "$tmp/stderr" >&2
        echo "Expected exit $expected, got $status for $*" >&2
        exit 1
    fi
}

printf 'SOS TEST\n' >"$tmp/message.txt"
expect_status 0 encode --text "SOS TEST" --tone 800 -o "$tmp/input.wav"
expect_status 0 decode "$tmp/input.wav" -o "$tmp/result.txt"
cmp "$tmp/message.txt" "$tmp/result.txt"
cmp "$tmp/message.txt" "$tmp/stdout"

# A wrong frequency must leave the previous result intact.
expect_status 1 decode "$tmp/input.wav" --tone 1500 -o "$tmp/result.txt"
cmp "$tmp/message.txt" "$tmp/result.txt"

expect_status 2 encode --text SOS --file "$tmp/message.txt" -o "$tmp/file.wav"
test ! -e "$tmp/file.wav"
expect_status 0 encode --file "$tmp/message.txt" -o "$tmp/file.wav"
expect_status 0 decode "$tmp/file.wav" --sensitivity 5
cmp "$tmp/message.txt" "$tmp/stdout"
echo "CLI tests passed"

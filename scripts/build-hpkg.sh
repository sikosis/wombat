#!/bin/sh

set -eu

binary=${1:-}
version=${2:-}
revision=${3:-1}

if [ -z "$binary" ] || [ -z "$version" ]; then
	echo "usage: $0 BINARY VERSION [REVISION]" >&2
	exit 2
fi
if ! command -v package >/dev/null 2>&1; then
	echo "wombat: Haiku's 'package' command is required to build an hpkg" >&2
	exit 2
fi
if ! command -v getarch >/dev/null 2>&1; then
	echo "wombat: Haiku's 'getarch' command is required to build an hpkg" >&2
	exit 2
fi
if [ ! -x "$binary" ]; then
	echo "wombat: package binary '$binary' is missing or not executable" >&2
	exit 2
fi
publish=${HPKG_PUBLISH:-1}
umami=${UMAMI:-umami}
if [ "$publish" = 1 ] && ! command -v "$umami" >/dev/null 2>&1; then
	echo "wombat: Umami command '$umami' was not found. Use HPKG_PUBLISH=0 to build locally." >&2
	exit 2
fi

architecture=$(getarch)
project_directory=$(pwd)
output_directory="$project_directory/build"
output="$output_directory/wombat-$version-$revision-$architecture.hpkg"
staging_directory=$(mktemp -d "$output_directory/hpkg.XXXXXX")
trap 'rm -rf "$staging_directory"' EXIT HUP INT TERM

mkdir -p "$staging_directory/bin" "$staging_directory/documentation/packages/wombat"
install -m 755 "$binary" "$staging_directory/bin/wombat"
install -m 644 README.md THIRD_PARTY.md "$staging_directory/documentation/packages/wombat"
sed \
	-e "s/@VERSION@/$version/g" \
	-e "s/@REVISION@/$revision/g" \
	-e "s/@ARCHITECTURE@/$architecture/g" \
	packaging/PackageInfo.in > "$staging_directory/.PackageInfo"

(cd "$staging_directory" && package create "$output")
if [ ! -f "$output" ]; then
	echo "wombat: package command did not create '$output'" >&2
	exit 2
fi
echo "created: $output"
if [ "$publish" = 1 ]; then
	"$umami" publish "$output"
fi

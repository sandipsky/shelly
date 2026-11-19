#!/usr/bin/env bash
# Packs Shelly into a .tar.gz that installs elsewhere with the install.sh inside it, for
# example from a dotfiles repository:
#
#   ./package.sh             dist/shelly-VERSION-ARCH.tar.gz: prebuilt, installs without building
#   ./package.sh --source    dist/shelly-VERSION-src.tar.gz: the sources, built on the target
#
#   tar -xzf shelly-VERSION-ARCH.tar.gz && shelly-VERSION-ARCH/install.sh --restart
#
# A prebuilt package runs only where its libraries are, in practice the distribution and
# release it was built on (its install.sh checks that first), and installs into the prefix
# it was built for, because the data directory is compiled in (BLD-02). A source package
# fits any distribution but needs the build dependencies (README.md) on the target.

set -euo pipefail

src=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)

say() { printf '==> %s\n' "$*"; }
die() {
  printf 'package.sh: %s\n' "$*" >&2
  exit 1
}

usage() {
  cat <<'EOF'
Usage: package.sh [options]

Writes a .tar.gz of Shelly that its own install.sh installs on another machine.

  --source           pack the sources of the committed HEAD instead of prebuilt files
  --prefix DIR       prefix the prebuilt files install into (default /usr/local)
  --build-dir DIR    build tree for the prebuilt files (default: build-release/ beside package.sh,
                     shared with install.sh)
  -o, --output FILE  the archive to write (default dist/shelly-VERSION-ARCH.tar.gz, or
                     dist/shelly-VERSION-src.tar.gz with --source)
  -h, --help         show this help
EOF
}

prefix=/usr/local
build_dir=""
output=""
source=0

while [ $# -gt 0 ]; do
  case $1 in
    --source) source=1 ;;
    --prefix | --build-dir | -o | --output)
      [ $# -ge 2 ] || die "$1 needs a value"
      case $1 in
        --prefix) prefix=$2 ;;
        --build-dir) build_dir=$2 ;;
        *) output=$2 ;;
      esac
      shift
      ;;
    --prefix=*) prefix=${1#*=} ;;
    --build-dir=*) build_dir=${1#*=} ;;
    --output=*) output=${1#*=} ;;
    -h | --help)
      usage
      exit 0
      ;;
    *) die "unknown option: $1 (see --help)" ;;
  esac
  shift
done

case $prefix in
  /*) ;;
  *) die "--prefix must be an absolute path: $prefix" ;;
esac
while [ "$prefix" != / ] && [ "${prefix%/}" != "$prefix" ]; do prefix=${prefix%/}; done

command -v meson >/dev/null 2>&1 || die "meson is not installed"
version=$(meson introspect --projectinfo "$src/meson.build" |
  python3 -c 'import json, sys; print(json.load(sys.stdin)["version"])')
commit=$(git -C "$src" rev-parse --short HEAD 2>/dev/null || echo unknown)

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

if [ "$source" = 1 ]; then
  [ "$commit" != unknown ] || die "--source packs the committed sources, but $src is not a git checkout"
  name=shelly-$version-src
  say "Packing the sources of $commit (uncommitted changes are not included)"
  # Files as committed (LF), whatever this checkout's core.autocrlf does to the working tree.
  git -C "$src" -c core.autocrlf=false archive --format=tar --prefix="$name/" HEAD | tar -x -C "$work"
  # The current installer, even before it is committed.
  install -m 755 "$src/install.sh" "$work/$name/install.sh"
else
  arch=$(uname -m)
  name=shelly-$version-$arch
  package=$work/$name
  mkdir -p "$package/root"
  build_args=(--prefix "$prefix" --destdir "$package/root")
  if [ -n "$build_dir" ]; then build_args+=(--build-dir "$build_dir"); fi
  "$src/install.sh" "${build_args[@]}"
  # Meson keeps the sources' modes, and on /mnt/c every file looks executable.
  find "$package/root" -type f ! -path '*/bin/*' ! -path '*/libexec/*' -exec chmod 644 {} +

  # A Windows checkout (core.autocrlf) gives CRLF text files. PAM would then look for the
  # stack "login\r" and refuse every password, so stop here rather than ship that.
  if crlf=$(grep -rlI $'\r' "$package/root/etc" "$package/root$prefix/share/applications" 2>/dev/null); then
    die "these files have CRLF line ends: $crlf. Check them out with LF (.gitattributes asks for it) and package again."
  fi

  install -m 755 "$src/install.sh" "$package/install.sh"
  install -m 644 "$src/README.md" "$src/THIRD_PARTY_NOTICES.md" "$package/"
  built_on=$(
    . /etc/os-release 2>/dev/null || true
    echo "${PRETTY_NAME:-$(uname -s)}"
  )
  # Read by install.sh, line by line (never sourced).
  cat >"$package/PACKAGE" <<EOF
name=shelly
version=$version
arch=$arch
prefix=$prefix
commit=$commit
built_on=$built_on
built_at=$(date -u +%Y-%m-%dT%H:%M:%SZ)
EOF
fi

output=$(realpath -m "${output:-$src/dist/$name.tar.gz}")
mkdir -p "$(dirname "$output")"
tar -C "$work" --owner=0 --group=0 --numeric-owner -czf "$output.part" "$name"
mv -f "$output.part" "$output"

say "Wrote $output ($(du -h "$output" | cut -f1))"
printf '    Install it with:  tar -xzf %s && %s/install.sh --restart\n' "$(basename "$output")" "$name"
if [ "$source" = 0 ]; then
  printf '    It runs on %s and similar systems, and installs into %s.\n' "$built_on" "$prefix"
fi

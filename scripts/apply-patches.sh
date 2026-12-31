#!/bin/sh
# Copyright (C) 2026 Joseph Maloney
# SPDX-License-Identifier: BSD-2-Clause
#
# apply-patches.sh: apply patches/*.patch, in name order, to the
# WebKit checkout (src/WebKit, or $WEBKIT_SRC). Called by utils/build-script.
#
# Safe to run any number of times. The patches applied last time are kept
# in the checkout's git folder (webkit-engine-patches/). When the list in
# patches/ is the same, nothing is done. When it changed (a patch added,
# removed or edited), the patches applied last time are taken off again in
# reverse order and the new list is applied. Patches may change the same
# files as earlier patches, since each is applied on top of the ones before.
#
# A checkout patched by an older copy of this script (no record) is checked
# the old way: if every patch reverse-applies on its own, they're taken as
# applied. A patch that doesn't apply stops the build (the pin moved and the
# patch needs updating).
#
# When the pin moves, fetch-source.sh stashes the applied patches (git stash)
# before checking out the new commit, and the next build applies them again.

set -eu

die() { echo "patches: $*" >&2; exit 1; }
say() { echo "patches: $*" >&2; }

root=$(cd "$(dirname "$0")/.." && pwd)
src=${WEBKIT_SRC:-${SRCROOT:-$root/src}/WebKit}
[ -d "$src/Source" ] || die "no WebKit checkout at $src (run utils/build-script --fetch-only)"

gitdir=$(git -C "$src" rev-parse --absolute-git-dir)
record=$gitdir/webkit-engine-patches

list=$(ls "$root"/patches/*.patch 2>/dev/null | sort) || true

same_as_record() {
	[ -d "$record" ] || return 1
	[ "$(ls "$record" | sort)" = "$(for p in $list; do basename "$p"; done)" ] || return 1
	for p in $list; do
		cmp -s "$p" "$record/$(basename "$p")" || return 1
	done
}

if same_as_record; then
	say "already applied: $(echo "$list" | wc -l | tr -d ' ') patches"
	exit 0
fi

if [ -d "$record" ]; then
	# Take off what was applied last time, newest first.
	for name in $(ls "$record" | sort -r); do
		git -C "$src" apply --reverse "$record/$name" ||
			die "can't take off $name (the checkout was changed by hand?)"
		say "took off $name"
		rm "$record/$name"
	done
	rmdir "$record"
elif [ -n "$list" ]; then
	# No record: an older script may have applied them, each on its own.
	all=1
	for p in $list; do
		git -C "$src" apply --reverse --check "$p" 2>/dev/null || { all=; break; }
	done
	if [ -n "$all" ]; then
		mkdir -p "$record"
		for p in $list; do cp "$p" "$record/"; done
		say "already applied (recorded now): $(echo "$list" | wc -l | tr -d ' ') patches"
		exit 0
	fi
fi

[ -n "$list" ] || { say "no patches"; exit 0; }
mkdir -p "$record"
for p in $list; do
	name=$(basename "$p")
	git -C "$src" apply "$p" ||
		die "$name doesn't apply to $src; it needs updating for this WebKit commit"
	cp "$p" "$record/"
	say "applied $name"
done

#!/bin/sh
set -e

MAKE_CMD=$1
GOAL=$2
BUILD=build
V=${V:-}
HOSTCC=${HOSTCC:-gcc}
LIMINE=${LIMINE:-limine}
export V SELFTEST TRACE NODISK HOSTCC LIMINE

step() {
	tag=$1
	label=$2
	shift 2
	if [ "$V" = 1 ]; then
		echo "$*"
	else
		printf '  %-5s %s\n' "$tag" "$label"
	fi
	"$@"
}

case $GOAL in
clean)
	step CLEAN "$BUILD" rm -rf "$BUILD"
	exit 0
	;;
distclean)
	step CLEAN "$BUILD" rm -rf "$BUILD"
	exit 0
	;;
esac

for f in config.h config.mk; do
	[ -f "$f" ] || step CP "$f" cp "config.def.${f#config.}" "$f"
done

sh scripts/build/genconf.sh
sh scripts/build/genrules.sh

if "$MAKE_CMD" --version 2>/dev/null | grep -q "GNU Make"; then
	exec "$MAKE_CMD" --no-print-directory -f mk/main.mk "$GOAL"
fi
exec "$MAKE_CMD" -f mk/main.mk "$GOAL"

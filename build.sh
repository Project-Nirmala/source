#!/bin/sh
#
# build.sh -- front end to Nirmala's make-based build system.
#
# Modeled after NetBSD's build.sh: a single POSIX shell entry point that
# wraps the Makefile/mk/main.mk machinery, lets you override build
# variables from the command line instead of editing config.mk by hand,
# and prints a summary of what it is about to do before doing it.
#
# Usage:
#	./build.sh [options] operation [operation ...]
#
# If no operation is given, "all" is assumed.

progname=${0##*/}
topdir=$(CDPATH= cd "$(dirname "$0")" && pwd)

# ----------------------------------------------------------------------
# Defaults.  These mirror the knobs genconf.sh/dispatch.sh already know
# about; build.sh just gives them a command-line front end.
# ----------------------------------------------------------------------
make=${MAKE:-make}
jobs=
verbose=
dryrun=
makeenv=
makevars=
operations=

valid_ops="all iso run run-gui debug limine repo test disk-reset clean distclean"

usage() {
	cat <<EOF
Usage: ${progname} [options] operation [operation ...]

 Operations (from the top-level Makefile):
    all          build the kernel, initrd, and ISO (default)
    iso          build build/nirmala.iso
    run          run the ISO in qemu
    run-gui      run the ISO in qemu with a display
    debug        run the ISO in qemu, waiting for a debugger (-s -S)
    limine       build the vendored limine bootloader
    repo         build the binary package repo under ports/
    test         run the test suite
    disk-reset   recreate build/disk.img
    clean        remove the build/ directory
    distclean    remove build/ (vendored limine/ is kept)

 Options:
    -h             print this help and exit
    -j NJOB        run NJOB make jobs in parallel (passed as make -jNJOB)
    -n             dry run: print the commands that would run, don't run them
    -x             verbose: show full commands instead of the "  CC foo.c"
                   style output (same as V=1)
    -V var=value   set a build variable, e.g. -V CROSS=x86_64-elf-
                   May be given more than once.  Shortcuts exist for the
                   variables genconf.sh already recognizes:
    -o CROSS       shortcut for -V CROSS=CROSS (cross toolchain prefix)
    -O OPTLEVEL    shortcut for -V OPTLEVEL=OPTLEVEL
    -D             build with debug symbols, no optimization
                   (shortcut for -V OPTLEVEL=0 -V DBGFLAG=-g)
    -W             treat warnings as errors (-V WERRFLAG=-Werror)
    -N             build without a disk image (shortcut for -V NODISK=1)

 Examples:
    ${progname}                    # same as: make all
    ${progname} -j8 all iso        # parallel build, then (re)build the ISO
    ${progname} -x run             # verbose build, then boot it in qemu
    ${progname} -o x86_64-elf- all # cross-compile with a prefixed toolchain
    ${progname} -n clean all       # show what a clean rebuild would run
EOF
}

say() {
	printf '%s: %s\n' "$progname" "$*" >&2
}

die() {
	say "$*"
	exit 1
}

# ----------------------------------------------------------------------
# Option parsing.
# ----------------------------------------------------------------------
while getopts 'hj:nxV:o:O:DWN' opt; do
	case $opt in
	h)
		usage
		exit 0
		;;
	j)
		case $OPTARG in
		''|*[!0-9]*) die "-j requires a numeric argument, got '$OPTARG'" ;;
		esac
		jobs=$OPTARG
		;;
	n)
		dryrun=1
		;;
	x)
		verbose=1
		;;
	V)
		case $OPTARG in
		*=*) ;;
		*) die "-V argument must be var=value, got '$OPTARG'" ;;
		esac
		makevars="${makevars}${makevars:+ }${OPTARG}"
		;;
	o)
		makevars="${makevars}${makevars:+ }CROSS=${OPTARG}"
		;;
	O)
		makevars="${makevars}${makevars:+ }OPTLEVEL=${OPTARG}"
		;;
	D)
		makevars="${makevars}${makevars:+ }OPTLEVEL=0 DBGFLAG=-g"
		;;
	W)
		makevars="${makevars}${makevars:+ }WERRFLAG=-Werror"
		;;
	N)
		makevars="${makevars}${makevars:+ }NODISK=1"
		;;
	\?)
		usage
		exit 1
		;;
	esac
done
shift $((OPTIND - 1))

if [ $# -eq 0 ]; then
	operations=all
else
	operations=$*
fi

for op in $operations; do
	case " $valid_ops " in
	*" $op "*) ;;
	*) die "unknown operation '$op' -- see '${progname} -h' for the list" ;;
	esac
done

# ----------------------------------------------------------------------
# cd to the top of the tree, the way NetBSD's build.sh does, so it can be
# invoked from anywhere.
# ----------------------------------------------------------------------
cd "$topdir" || die "cannot cd to $topdir"

# ----------------------------------------------------------------------
# Translate -x / verbose into the V=1 knob dispatch.sh already honors.
# ----------------------------------------------------------------------
[ -n "$verbose" ] && makevars="${makevars}${makevars:+ }V=1"

makeargs=$make
[ -n "$jobs" ] && makeargs="$makeargs -j$jobs"
for op in $operations; do
	makeargs="$makeargs $op"
done
[ -n "$makevars" ] && makeargs="$makeargs $makevars"

say "operations: $operations"
[ -n "$makevars" ] && say "build variables: $makevars"
[ -n "$jobs" ] && say "parallel jobs: $jobs"
say "running: $makeargs"

if [ -n "$dryrun" ]; then
	exit 0
fi

# shellcheck disable=SC2086
exec $makeargs

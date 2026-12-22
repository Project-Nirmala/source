# Nirmala ports

`APPINDEX` maps a package name to the address of its build script:

    pkgname pkgaddress [sha256-of-build-script]

`pkgaddress` is an absolute URL, an absolute path, or a path relative to the
directory that holds `APPINDEX`.

A build script is plain sh that defines `pkgname`, `pkgver`, `pkgrel`,
`pkgdesc`, `depends`, `source` and `sha256` (one checksum per source, in order),
plus an optional `build()` and a required `package()`. `package()` installs
into `$pkgdir`; `$srcdir` holds the extracted sources. Relative `source`
entries are resolved against the `APPINDEX` directory, `git+URL#ref` clones a
repository.

Serve the directory over HTTP (`python3 -m http.server 8080`) and point
`APPINDEX_URL` in `/etc/nirpkg.conf` at it.

## Dependencies

`depends` entries may carry a constraint: `zlib>=1.3`, `libx11=1.8.7`, `lua<5.5`
(`>=`, `<=`, `=`, `>`, `<`; a version without `-rel` ignores the release).
`provides` names what a package stands in for (`dash`, or `dash=0.5.12` to
satisfy versioned dependencies). `conflicts` lists packages that cannot be
installed together with it. Cycles, missing packages and unmet constraints stop
the install before anything is built.

## Build options

A build script can ask the person installing it questions by defining
`choices`, one option per line as `NAME|type|default|prompt|labels`:

    choices="
    WITH_X|yn|y|Build with X11 support?
    MODKEY|menu|1|Modifier key|Alt (Mod1),Super (Mod4)
    FONTS|multi|1,3|Fonts to install|DejaVu,Misc fixed,Terminus
    "

- `yn` asks `[Y/n]`; `NAME` is `1` or `0` in `build()` and `package()`.
- `menu` lists the comma separated labels as `1)`, `2)`, ...; `NAME` is the
  number picked and `NAME_LABEL` its label.
- `multi` accepts numbers (`1,3`), `A` for all and `N` for none; `NAME` is the
  space separated numbers and `NAME_LABEL` the comma joined labels.

The default is the number or `y`/`n` given in the third field. nirpkg asks
before building, only on a terminal and not with `-y`. Answers are saved in
`/var/db/nirpkg/choices/<pkg>` and reused on later installs and upgrades;
`pkg configure <pkg>` asks again. `NIRPKG_<NAME>=value` answers an option
without a prompt (`NIRPKG_MODKEY=2 nirpkg -y install dwm`). The cached binary
is keyed on the answers, so each combination is built once. `pkg info <pkg>`
lists a package's options. `depends` is resolved before any question is asked,
so it cannot depend on an answer.

## External repositories

`pkg repo add <name> <APPINDEX url>` registers another repository
(stored in `/etc/nirpkg.repos`, one `name url` per line; `main` is the
`APPINDEX_URL` from `/etc/nirpkg.conf` and always comes first). Every repository
has its own relative addresses. When two repositories provide the same package
the earlier one wins; pick another with `pkg install name@repo`. Upgrades
stay on the repository a package was installed from.

Build scripts run as root, so only add repositories you trust. Prefer `https://`
repositories and list the sha256 of every build script in `APPINDEX`
(`NIRPKG_REQUIRE_SUMS=1` refuses entries without one).

## Base system repository

`make repo` runs `scripts/repo/mkrepo.sh`, which splits the built root filesystem into
binary packages (`nirmala-libc`, `nirmala-core`, `sbase-bin`, `dash-bin`, `curl-bin`, `pkg`,
`limine`, `nirmala-kernel`, ...) plus a meta package `base`, and writes
`build/repo/{APPINDEX,base/*.sh,dist/*.tar.gz}`. Serve that directory over HTTP(S)
and set `APPINDEX_URL` (default `https://project-nirmala.github.io/APPINDEX`).

The installer uses it with `install -p base [-r APPINDEX-url]` (or the Source menu
item): `pkg image` downloads the package set, assembles the boot image and
extracts the kernel and boot loader; the image is written to the boot partition.

## Layout

`main/` holds the ports the base system and the toolchain depend on (`dash`, `gzip`, `awk`, `bsdtools`,
`sbase`, `bearssl`, `curl`, `zlib`, `git`) the compression family (`bzip2`, `zstd`, `lz4`) and build tools (`samurai`, `pkgconf`, `yacc`, `m4`) and `opendoas`. `extra/` holds
optional ports (`tree`, `lua`, `xxhash`, `brotli`, `cjson`, `pcre2`, `expat`, `dwm`, `dmenu`, `st`). `extra/gnu/` is the GNU
collection (`gmake`). Both are listed in the same
`APPINDEX`; the directory only groups the build scripts.

## Repository

`make repo` (scripts/repo/mkrepo.sh) builds the binary packages and merges this directory into
`build/repo`: `main/`, `extra/` and `dist/` are copied and the entries of this `APPINDEX` are appended
to the generated one, so `build/repo` is a single repository holding both. Host `build/repo` and point
`APPINDEX_URL` at its `APPINDEX`. A port name that clashes with a base package aborts the merge.

## Tool names

BSD-derived tools (`yacc`, `m4`) keep their plain names. A GNU tool is installed with a `g` prefix
(`gmake`, `gm4`, `gsed`) and a BSD tool whose name would clash with another provider gets a `b` prefix
(`bmake`), so the two families can be installed side by side.

## Naming

A plain name (`dash`, `curl`, `sbase`) is a port built from source by `pkg`. A prebuilt
binary package from the base repository ends in `-bin` (`dash-bin`, `curl-bin`). `devel` is a meta
package with everything a port needs to build.

## Output

`pkg` is verbose by default: `==>` marks a package-level step, `->` a detail (download with size,
checksum, extract, `build`, `package`) and build output is indented under its package. A failed build
stops with the log path. `pkg -q ...` (or `NIRPKG_VERBOSE=0`) prints only the `==>` lines and shows the
last lines of the log when a build fails.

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

## External repositories

`nirpkg repo add <name> <APPINDEX url>` registers another repository
(stored in `/etc/nirpkg.repos`, one `name url` per line; `main` is the
`APPINDEX_URL` from `/etc/nirpkg.conf` and always comes first). Every repository
has its own relative addresses. When two repositories provide the same package
the earlier one wins; pick another with `nirpkg install name@repo`. Upgrades
stay on the repository a package was installed from.

Build scripts run as root, so only add repositories you trust. Prefer `https://`
repositories and list the sha256 of every build script in `APPINDEX`
(`NIRPKG_REQUIRE_SUMS=1` refuses entries without one).

## Base system repository

`make repo` runs `scripts/mkrepo.sh`, which splits the built root filesystem into
binary packages (`nirmala-libc`, `nirmala-core`, `sbase`, `dash`, `curl`, `nirpkg`,
`limine`, `nirmala-kernel`, ...) plus a meta package `base`, and writes
`build/repo/{APPINDEX,base/*.sh,dist/*.tar.gz}`. Serve that directory over HTTP(S)
and set `APPINDEX_URL` (default `http://10.0.2.2:8080/APPINDEX`).

The installer uses it with `install -p base [-r APPINDEX-url]` (or the Source menu
item): `nirpkg image` downloads the package set, assembles the boot image and
extracts the kernel and boot loader; the image is written to the boot partition.

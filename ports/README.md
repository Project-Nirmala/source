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

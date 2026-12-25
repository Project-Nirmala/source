pkgname=git-bin
handle=git
pkgver=2.47.1
pkgrel=3
pkgdesc="git (with http and https transports, LibreSSL) built from source (prebuilt)"
depends="zlib libcurl libressl"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-git-2.47.1-3/git-2.47.1-3-x86_64.tar.gz"
sha256="7e6e637b7d77c750597e1a406f4ca0abe713a738e0bff150244c9c8486075348"

build() {
    :
}

package() {
    cp -R "$srcdir/git-2.47.1-3/." "$pkgdir/"
}

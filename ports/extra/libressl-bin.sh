pkgname=libressl-bin
handle=libressl
pkgver=4.3.1
pkgrel=2
pkgdesc="TLS and cryptography libraries (libcrypto, libssl, libtls) (prebuilt)"
depends="devel"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-libressl-4.3.1-2/libressl-4.3.1-2-x86_64.tar.gz"
sha256="b1fe4e22b8f7fa2959867c0e67665687819acd05f12dfe4983c07449691f3b66"

build() {
    :
}

package() {
    cp -R "$srcdir/libressl-4.3.1-2/." "$pkgdir/"
}

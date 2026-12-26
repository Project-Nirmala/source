pkgname=openssh-bin
handle=openssh
pkgver=10.6p2
pkgrel=1
pkgdesc="OpenSSH client, server, sftp and key tools (prebuilt)"
depends="libressl zlib"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-openssh-10.6p2-1/openssh-10.6p2-1-x86_64.tar.gz"
sha256="8275072cfe35ebc57d7f30f38e420114252ad8eb789bd75db9b5811d6cfb7b96"

build() {
    :
}

package() {
    cp -R "$srcdir/openssh-10.6p2-1/." "$pkgdir/"
}

pkgname=xlinks-bin
handle=xlinks
pkgver=2.8
pkgrel=1
pkgdesc="Links web browser with X11 graphics (prebuilt)"
depends="zlib bzip2 bearssl libpng xorgproto libx11 libxcb libxau libxdmcp xorg-server"
source="https://github.com/Project-Nirmala/project-nirmala.github.io/releases/download/bin-xlinks-2.8-1/xlinks-2.8-1-x86_64.tar.gz"
sha256="e2775b863c6b270076710b15a95179d3790ff809da46e306c4534787bcacc59e"

build() {
    :
}

package() {
    cp -R "$srcdir/xlinks-2.8-1/." "$pkgdir/"
}

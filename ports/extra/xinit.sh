pkgname=xinit
pkgver=1.4.2
pkgrel=3
pkgdesc="X session starter (xinit and startx) for Xnirmala"
depends="devel xorgproto libx11 libxcb libxau libxdmcp xorg-server st xauth"
source="http://archive.ubuntu.com/ubuntu/pool/main/x/xinit/xinit_1.4.2.orig.tar.gz dist/xinit-gen-nirmala-1.4.2.tar.gz"
sha256="9121c9162f6dedab1229a8c4ed4021c4d605699cb0da580ac2ee1b0c96b3f60e dbe39b1d5ceca59893cddd2b371a112d02f30877556d5fb92c43e4467bff21db"

build() {
    cd "$srcdir/xinit-1.4.2"
    sed 's|default_server = "X";|default_server = "/etc/X11/xinit/xserverrc";|; s|default_client\[\] = {.*};|default_client[] = {"/etc/X11/xinit/xinitrc", NULL};|' xinit.c > xinit.c.new
    mv xinit.c.new xinit.c
    cc -O2 -D_DEFAULT_SOURCE -D_BSD_SOURCE -DBINDIR='"/usr/bin"' -o xinit xinit.c -lX11 -lxcb -lXau -lXdmcp
}

package() {
    cd "$srcdir/xinit-1.4.2"
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/etc/X11/xinit"
    cp xinit "$pkgdir/usr/bin/xinit"
    cp "$srcdir/xinit-gen/startx" "$pkgdir/usr/bin/startx"
    cat > "$pkgdir/etc/X11/xinit/xserverrc" <<'EOT'
#!/bin/sh
if [ ! -d /tmp/.X11-unix ]; then
    mkdir -p /tmp/.X11-unix
    chmod 1777 /tmp/.X11-unix
fi
exec /usr/bin/Xnirmala "$@" -nolisten tcp -fp built-ins -noreset > "${HOME:-/tmp}/.Xnirmala.log" 2>&1
EOT
    cat > "$pkgdir/etc/X11/xinit/xinitrc" <<'EOT'
#!/bin/sh
if command -v guest-clip > /dev/null 2>&1; then
    guest-clip &
fi
if command -v dwm > /dev/null 2>&1; then
    exec dwm
fi
exec st
EOT
    chmod 755 "$pkgdir/usr/bin/xinit" "$pkgdir/usr/bin/startx" "$pkgdir/etc/X11/xinit/xserverrc" "$pkgdir/etc/X11/xinit/xinitrc"
}

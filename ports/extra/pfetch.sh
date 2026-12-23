pkgname=pfetch
pkgver=1.9.4
pkgrel=3
pkgdesc="Small system information tool written in POSIX sh"
depends=""
source="https://github.com/Un1q32/pfetch/archive/refs/tags/1.9.4.tar.gz"
sha256="204e18105a138f9133e7d21c80dd079dcfe226237bc7c224711ae7b86b272c5a"

build() {
    cd "$srcdir/pfetch-$pkgver"
    awk '
    /^get_[a-z]+\(\)/ { fn = $1; sub(/\(.*/, "", fn) }
    { print }
    fn == "get_ascii" && /case .* in/ && !art++ {
        print "        ([Nn]irmala*)\n            read_ascii 6 <<\"NIR\""
        print " o  .-\"\"\"\"-.\n  o/        \\\no |  @    @  |\n  /          \\\n (__/\\____/\\__)\nNIR\n        ;;"
    }
    /case \$os in/ && !done[fn]++ {
        if (fn == "get_os")
            print "        (Nirmala*) distro=\"NirmalaSYS $(uname -r)\" ;;"
        if (fn == "get_host")
            print "        (Nirmala*) host=\"$(sysctl -n hw.vendor) $(sysctl -n hw.product)\" ;;"
        if (fn == "get_uptime")
            print "        (Nirmala*) s=$(sysctl -n kern.uptime) ;;"
        if (fn == "get_memory")
            print "        (Nirmala*)\n            mem_full=$(($(sysctl -n hw.physmem) / 1024 / 1024))\n            mem_used=$((mem_full - $(sysctl -n vm.freemem) / 1024 / 1024))\n        ;;"
    }
    ' pfetch > pfetch.nirmala
}

package() {
    mkdir -p "$pkgdir/bin"
    cp "$srcdir/pfetch-$pkgver/pfetch.nirmala" "$pkgdir/bin/pfetch"
    chmod 755 "$pkgdir/bin/pfetch"
}

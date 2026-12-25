pkgname=openssh
pkgver=10.6p2
pkgrel=1
pkgdesc="OpenSSH client, server, sftp and key tools"
depends="devel libressl zlib"
source="https://github.com/openssh/openssh-portable/archive/refs/tags/V_10_6_P2.tar.gz dist/openssh-nirmala-10.6p2.tar.gz"
sha256="c93873149687f9c80226dced4a4588ad7d0ad1bcd0b3220b0bb155ac836e8719 7e1dc567a6383a11767b4c012cf9211acb39e67f9f3b2d4147864b116472c6b4"

pcc() {
    export PFLAGS="$1"
    shift
    if command -v pkgparallel >/dev/null 2>&1; then par="pkgparallel ${JOBS:+-j $JOBS}"; else par="xargs -n 1"; fi
    printf '%s\n' "$@" | $par sh -c 'echo "  CC ${1%:*}"; cc $PFLAGS -c "${1%:*}" -o "${1##*:}"' sh
}

build() {
    cd "$srcdir/openssh-portable-V_10_6_P2"
    N="$srcdir/openssh-nirmala"
    cp "$N/config.h" config.h
    cp "$N/nirdns.c" openbsd-compat/nirdns.c
    sed 's/_PATH_PRIVSEP_CHROOT_DIR) == -1)$/_PATH_PRIVSEP_CHROOT_DIR) == -1 \&\& errno != ENOSYS)/' sshd-auth.c > sshd-auth.tmp
    mv sshd-auth.tmp sshd-auth.c
    CF="-O2 -I. -I$N/include -I$N/shim -include $N/shim/nirssh.h -D_XOPEN_SOURCE=600 -D_BSD_SOURCE -D_DEFAULT_SOURCE -D_GNU_SOURCE -DHAVE_CONFIG_H"
    CF="$CF -DSSHDIR=\"/etc/ssh\" -D_PATH_SSH_PROGRAM=\"/usr/bin/ssh\" -D_PATH_SSH_ASKPASS_DEFAULT=\"/usr/libexec/ssh-askpass\""
    CF="$CF -D_PATH_SFTP_SERVER=\"/usr/libexec/sftp-server\" -D_PATH_SSH_KEY_SIGN=\"/usr/libexec/ssh-keysign\""
    CF="$CF -D_PATH_SSHD_SESSION=\"/usr/libexec/sshd-session\" -D_PATH_SSHD_AUTH=\"/usr/libexec/sshd-auth\""
    CF="$CF -D_PATH_SSH_PKCS11_HELPER=\"/usr/libexec/ssh-pkcs11-helper\" -D_PATH_SSH_SK_HELPER=\"/usr/libexec/ssh-sk-helper\""
    CF="$CF -D_PATH_SSH_PIDDIR=\"/var/run\" -D_PATH_PRIVSEP_CHROOT_DIR=\"/var/empty\""
    mkdir -p obj/compat
    SRCS=
    for f in $(cat "$N"/*.list | tr ' ' '\n' | sort -u); do
        if [ -f "openbsd-compat/$f.c" ] && [ ! -f "$f.c" ]; then
            SRCS="$SRCS openbsd-compat/$f.c:obj/$f.o"
        else
            SRCS="$SRCS $f.c:obj/$f.o"
        fi
    done
    pcc "$CF" $SRCS
    for l in libssh compat; do
        O=
        for f in $(cat "$N/$l.list"); do O="$O obj/$f.o"; done
        rm -f "lib${l#lib}.a"
        ar rcs "lib${l#lib}.a" $O
    done
    for p in ssh sshd sshd-session sshd-auth ssh-keygen scp sftp sftp-server ssh-add ssh-agent ssh-keyscan; do
        O=
        for f in $(cat "$N/$p.list"); do O="$O obj/$f.o"; done
        cc -o "$p" $O libssh.a libcompat.a -lcrypto -lz
    done
}

package() {
    cd "$srcdir/openssh-portable-V_10_6_P2"
    mkdir -p "$pkgdir/usr/bin" "$pkgdir/usr/sbin" "$pkgdir/usr/libexec" "$pkgdir/etc/ssh" "$pkgdir/var/empty" "$pkgdir/var/run"
    cp ssh ssh-keygen scp sftp ssh-add ssh-agent ssh-keyscan "$pkgdir/usr/bin/"
    cp sshd "$pkgdir/usr/sbin/"
    cp sshd-session sshd-auth sftp-server "$pkgdir/usr/libexec/"
    cp ssh_config sshd_config moduli "$pkgdir/etc/ssh/"
    echo "IPQoS none" >> "$pkgdir/etc/ssh/sshd_config"
    echo "IPQoS none" >> "$pkgdir/etc/ssh/ssh_config"
    chmod 755 "$pkgdir"/usr/bin/* "$pkgdir"/usr/sbin/* "$pkgdir"/usr/libexec/* "$pkgdir/var/empty"
}

# Hello GTK 3

This program opens a GTK 3 window with a label and a Close button. It uses the
Papaya GDK backend when GTK 3 is built with that backend enabled.

## Build the ISO and package repository

From the Nirmala project root, run:

```sh
make repo
```

This builds `build/nirmala.iso` and `build/repo`. The example source is copied
into the ISO at `/usr/share/examples/hellogtk`.

## Boot the ISO

Start the repository server in one host terminal:

```sh
python3 -m http.server 8080 --bind 0.0.0.0 --directory build/repo
```

In another host terminal, boot the ISO with its GUI display:

```sh
make run-gui
```

Log in at the serial console. QEMU's user-mode network exposes the host at
`10.0.2.2`, so the guest can use the local repository with:

```sh
export APPINDEX_URL=http://10.0.2.2:8080/APPINDEX
```

Once GTK 3 and its dependencies are installed, build and open the window:

```sh
cd /usr/share/examples/hellogtk
make
GDK_BACKEND=papaya ./hellogtk
```

The `gtk3` port and its dependencies build from source and need `python3` and
`meson`, which Nirmala does not provide yet. The final two commands cannot
succeed until those are available or a prebuilt `gtk3` package is published.

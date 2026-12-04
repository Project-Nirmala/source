Standalone copy of the nircc toolchain with shared-object (.so) support
(from nircc-toolchain-shared-so.zip).

This is intentionally NOT merged into bin/nircc and bin/nirld:

- bin/nircc/src has enc.c (built-in encoder); this tree emits assembly and
  uses the separate assembler in as/ (niras).
- ld/ here adds dyn.c and script.c (shared objects, linker scripts) and the
  driver adds -Wl, -Xlinker, -dumpmachine, -M* and related flags.

Build and test on a Linux host:

    make
    cd ld && sh tests/run.sh

Merging into the Nirmala build means replacing bin/nircc and bin/nirld,
adding bin/niras, and pointing the driver at the in-system assembler.

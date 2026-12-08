# RAMSES → POK queuing smoke test

This experimental path runs the existing ARINC 653 queuing model through
RAMSES 2.0.1.202307092238 on OSATE 2.13.0. It uses no GUI, debugger, or
generated Makefile. Use Linux x86-64, a JDK 21, aria2, unzip, and the normal
POK Meson/QEMU dependencies. The paths passed to the scripts should not
contain spaces or commas (limitations of the old Eclipse/RAMSES tooling).

From the repository root:

```sh
work=$(mktemp -d)
build-aux/ramses/install "$work/osate"
build-aux/ramses/generate "$work/osate" "$work/generated"
meson setup "$work/build" -Dpok_tests= -Dramses_output="$work/generated"
meson test -C "$work/build" --print-errorlogs ramses_queueing
```

Set `OSATE_ARCHIVE` to a local copy of the OSATE archive to skip the
download; the installer still checks its SHA-256.

You can reuse an existing installation of the pinned RAMSES/OSATE pair.
Each generation requires a new output directory; it doesn't modify the
installation or the source checkout. The installer fetches the plugins
from their public p2 sites; availability is an external dependency.

The launcher reloads the refined model as an Eclipse workspace resource,
so OSATE can resolve its property references. It replaces the final
Make invocation with an empty workflow. The test-specific adapter then
reconciles ordering and resource budgets with POK, and disables generated
health-monitor initialization. Meson builds separate partition libraries
and uses the generated routing, tasks, and glue. The receiver must observe
exactly `0, 1, 2` in order and QEMU must shut down. This is coverage for
this model's queuing path, not general RAMSES or health-monitor support.

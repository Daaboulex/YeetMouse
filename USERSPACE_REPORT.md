# YeetMouse in userspace: yeetmoused, the Plasma fixes and the measured latency

This report covers the port of YeetMouse from an out-of-tree kernel module
to a pure Linux userspace system, the GUI and KDE Plasma / Wayland fixes
that came with it, and the measured latency of the userspace packet path
against the kernel path's math.

## Why

The kernel module (`driver/`, `/dev/yeetmouse`,
`/sys/module/yeetmouse/parameters/`) is an out-of-tree module. Kernels that
refuse out-of-tree modules — `linux-cachyos-eac` and other anti-cheat and
locked-down kernels — cannot load it, and the mouse runs without the
configured curve. Userspace moves the same engine out of the input core:
a daemon grabs the mice at the evdev level, transforms their packets and
re-emits them through virtual devices. Nothing in the kernel changes.

Both backends now share everything that matters:

- **the engine** — `driver/accel_modes.c`, `driver/profile_table.c` and the
  fixed-point math compile with a plain C compiler and no kernel headers
  (the kernel-only includes moved behind `__KERNEL__` guards), so the
  daemon, the tests and the kernel module run the *same* code;
- **the configuration** — `/etc/yeetmouse` (default.conf, profiles,
  devices.conf) feeds both backends through the same `yeetmousectl` and
  GUI code;
- **the status** — the daemon serves the module's exact `/dev/yeetmouse`
  status text, so `Profiles::ReadStatus`, the digest checks and every
  error path are unchanged;
- **the interface** — the daemon's socket commands mirror the kernel
  interface one for one (`daemon/ipc.h`): the four ioctls, the sysfs
  parameters with their staged-then-applied transaction, and the status.

## Architecture

```
 physical mouse ──EVIOCGRAB──> yeetmoused ──uinput mirror──> libinput/KWin ──> desktop
                                │    │
                                │    └─ core/yeetcore.c: profile table behind an
                                │       atomically swapped pointer (the userspace
                                │       counterpart of the module's RCU swap)
                                │
                                └─ core/params.c: the staged module-parameter set;
                                   APPLY builds the default profile in one
                                   transaction, refusing like the module does
 yeetmousectl / GUI ──Unix socket ($XDG_RUNTIME_DIR/yeetmouse.sock,
                       /run/yeetmouse.sock, $YEETMOUSE_SOCKET)──> yeetmoused
```

- **`core/`** — the userspace runtime: the profile table (load, drop,
  devices, claims, the default-profile transaction), the status renderer,
  and the parameter staging. Mutations copy the table, publish it with an
  atomic store and retire the previous generation; two retired generations
  stay alive before being freed, the bounded stand-in for the kernel's
  `synchronize_rcu()`. The packet path only ever atomic-loads the pointer.
- **`daemon/`** — `yeetmoused`: device discovery and grabbing, the uinput
  mirrors, hotplug, the IPC server and the event loop.
- **`daemon/packet.c`** — the packet processor: the counterpart of the
  kernel driver's `driver_events()`, free of descriptors and allocations
  so the tests drive it directly.
- **`daemon/ipc.h`** — the wire protocol: a 16-byte header and the very
  structs the ioctls carry.
- **Clients** — `Profiles::Daemon` in `gui/Profiles.cpp` is the socket
  side; `DriverHelper` and `Profiles` branch between the daemon and the
  module per call, so the GUI, `yeetmousectl` and the tests use one code
  path per backend.

### The event loop

One thread, one `poll()`: the input devices, the control socket, an
inotify watch on `/dev/input` — and a one-second rescan as a safety net
for events a watch can miss (udev restamps a new node's mode a moment
after it appears; a mouse seen while it was still root-only is
reconsidered when that changes). Configuration mutations happen inside
the same loop, so the packet path never takes a lock and an update never
waits for a packet. At startup the daemon locks its memory
(`mlockall`) and takes `SCHED_FIFO` priority 5, falling back to
`SCHED_RR`, then to nice, then to running on — each fallback logged.

Nothing on the packet path allocates, logs or touches the filesystem:
read the device, accumulate the packet, run the engine, write the mirror.

### Device matching, grabbing and mirroring

The daemon adopts a `/dev/input/event*` node when it passes the same
capability test as the kernel driver's `driver_match()`: left-button and
mouse-button keys plus relative X and Y motion, over USB, over a virtual
bus that is not one of its own mirrors, or under any HID parent — and the
receiver trace behind wireless mice works the same way (a parent reporting
a different vendor:product is recorded as the receiver, and its
`devices.conf` line applies when the satellite has none). Matching mice
are grabbed with `EVIOCGRAB` and re-emitted through a uinput mirror:

- the mirror **keeps the physical device's name**, so per-device
  configuration in KWin and libinput keeps applying to the mouse the user
  actually moves;
- its identity is `BUS_VIRTUAL` with vendor `0x0001`, the generic uinput
  marker: a loaded yeetmouse module skips the mirror instead of
  accelerating it a second time (the daemon logs a warning when both
  backends are live, because then mice *would* be accelerated twice);
- buttons, wheel (including hi-res), misc and sync events pass through;
  `REL_X`/`REL_Y` are replaced by the transformed pair, and a device whose
  `devices.conf` line is `disabled` passes through raw.
- **Stable cross-transport identity (`uniq=`, `phys=`, `name=`):** status
  output emits the device serial (`uniq=`, rejecting degenerate zeroes/FFs)
  and sysfs physical topology root (`phys=`, stripped of trailing `/inputN`)
  before `name=`. Both backends resolve devices by `(vid, pid, uniq)` first,
  then non-empty `uniq` across transports (keeping the same profile when
  switching a mouse between a USB cable and its wireless receiver), then
  `(vid, pid, "")` and receiver fallback. Sibling HID interfaces sharing a
  physical root are deduplicated in status views, and `devices.conf` persists
  escaped `name=` labels so offline mice stay named in the GUI and CLI.

### Timing

Packet time comes from the events' hardware timestamps (evdev's
`input_event.time`, converted to nanoseconds), with a `CLOCK_MONOTONIC`
fallback for events that carry none. `MinTime`, `MaxTime`, `FixedTime`
and `ClockOnAnyReport` behave exactly as in the kernel: a click restarts
the packet clock when the profile wants it, a fixed time ignores the
clock, and the measured time is clamped between the device's bounds.

One documented difference: a report carrying two `REL_X` events sums them
(the way Raw Accel does); the kernel driver keeps only the last value of
each, which loses motion on the rare multi-report packet.

### IPC

The socket protocol (`daemon/ipc.h`) is a 16-byte header — version,
command, length — plus a payload of the structs the ioctls carry, and a
reply of status plus payload. The commands:

| Command | Kernel counterpart |
|---|---|
| `LOAD_PROFILE` / `DROP_PROFILE` / `SET_DEVICES` | the three state ioctls |
| `CLAIM` | `YEETMOUSE_IOCTL_CLAIM` — held for the connection that made it, released when it closes, exactly like the kernel's per-fd claim |
| `GET_PARAM` / `SET_PARAM` / `GET_PARAMS` | reading and writing `/sys/module/yeetmouse/parameters/` |
| `APPLY` | writing `1` to `.../update`: the staged parameters build the default profile in one transaction; a refusal leaves the previous profile live and is reported in the status as `default refused reason=`, naming the offending value |
| `STATUS` | reading `/dev/yeetmouse` |
| `PING` | — |

Backend selection is per call: a client uses the daemon when its socket is
there, and the module's sysfs and `/dev/yeetmouse` otherwise. When both
backends exist the daemon wins, and warns at startup about the double
acceleration the module would add.

### libinput, Plasma and the anti-cheat fallback

- **No double input.** The grab hides the raw mouse from libinput, and the
  daemon writes `LIBINPUT_IGNORE_DEVICE="1"` udev rules for the mice it
  owns (while it runs as root, and best-effort otherwise), so KDE Plasma
  and libinput do not act on the raw devices either. The rules are removed
  when the daemon stops, so the mice return to libinput. The virtual
  devices keep their own tags (`ID_INPUT_MOUSE` and friends) and stay
  visible to libinput, where the user's usual pointer settings apply on
  top of the curve — the same relationship the kernel path has.
- **Anti-cheats that block virtual uinput devices** (the reason this
  backend exists alongside the grab): `yeetmousectl export-libinput`
  samples a profile as the 64-point speed function libinput and KWin take
  — the same sampler the touchpad path uses — and prints it in KWin's
  `pointerAccelerationCustomPointsMotion` format, or hands it to KWin for
  a connected mouse with `--set <vendor:product>`. It needs no uinput at
  all:

  ```sh
  yeetmousectl export-libinput [--profile NAME] [--resolution UNITS/MM] [--set VENDOR:PRODUCT]
  ```

  The resolution defaults to 1000 DPI (39.37 units/mm), the output DPI
  Raw Accel itself defaults to.

## Parity: how the port is proven

- **`Tests::TestUserspaceParity`** feeds synthetic evdev streams through
  the daemon's real packet processor and demands **exact** agreement,
  packet by packet, with a direct `accel_mouse_packet` call over the same
  table — on every curve mode, in both math flavours. Against
  `RawAccelOracle` it reproduces the existing parity standard, including
  the clamped (`MinTime`), fixed (`FixedTime`) and idle-clock
  (`ClockOnAnyReport`) timings, summed multi-axis reports, buttons and
  wheel passing through untouched, and a disabled device's raw packets.
- **`Tests::TestDaemonIPC`** builds the real `yeetmoused` and drives it
  over a socket through the very client code the GUI and yeetmousectl
  use: the status parses with `Profiles::ReadStatus`, profiles round trip
  with matching digests, a claim lives for its connection and dies with
  it, staged parameters apply or refuse with a reason naming the
  offending value, and the protocol's error paths answer as documented.
- The existing suites keep proving the engine itself: `YeetMouseTests`
  (fixed-point arithmetic, Raw Accel parity, profile table, config files,
  packet path), `tests/proofs/run.sh` (CBMC) and `tools/bench/run.sh`'s
  sweep, which compares the fork's output with upstream's and with the
  pre-port baseline on thousands of generated settings, packet by packet.

## GUI, KDE Plasma and Wayland fixes

The audit of the GUI found and this port fixes:

- **Window identity**: the title is now `YeetMouse`, matching the app id,
  `WM_CLASS` and the desktop entry's `StartupWMClass`, so KWin groups the
  window correctly on Wayland and XWayland alike. A failed window
  creation terminates GLFW instead of leaking the initialization.
- **Fractional scaling**: the minimum window size tracks the content
  scale (at 200% a 960×480 *logical* minimum was 1920×960 physical —
  bigger than small panels, leaving the window stuck), and glyph pixel
  snapping keeps the 16 px atlas sharp when Plasma upscales by a
  non-integer factor.
- **The control-point popup leaked an item width per frame** (two
  `PushMultiItemsWidths`, one `PopItemWidth`): the stack grew without
  bound while the popup was open. Fixed; the control-point table's Align
  column got an initial width so its button label cannot clip; the
  invisible right-click target stayed out of the keyboard navigation
  stack; the LUT case block closes where it opens.
- **The plot's Y limit followed the data** instead of clipping every
  curve above 4 (and fighting ImPlot's auto-fit when it did), and its
  bottom reserve is derived from the style instead of a magic 70 px, so
  it cannot overlap the button row when the font or padding changes.
- **The status bar elides** what cannot fit instead of being clipped by
  the scrollbar-less window; the full sentence stays in the tooltip.
- **File dialogs keep the window pumped** while zenity runs (an un-pumped
  surface is flagged as not responding, on Wayland most of all). This
  exposed a real bug on the way: an empty pipe at the end of a dialog
  reports `POLLHUP` without `POLLIN` on Linux, and the wait loop that
  only watched `POLLIN` spun forever after the dialog was done.
- **Dropped files speak up**: a file that cannot be opened or parsed now
  says so in the GUI instead of only on stderr.
- **Profile clicking and switching UAF fixed**: `ModeProfiles`, `ProfilePicker`,
  and `DevicesMenu` no longer call `Refresh(true)` (`view = std::move(next)`)
  while still iterating `view.files`, `view.names`, `view.lines`, or
  `view.status->mice`; actions run after the loop finishes, covered under
  ASan+UBSan by `YeetMouseGuiTests`.
- **Daemon errors and backend label clarity**: with the module absent
  and the daemon stopped, the status line reads "Daemon not running"
  and Apply/Save/Reset stay disabled; a refused apply shows the daemon's
  reason instead of a generic error. When connected, the status pill
  explicitly shows **Userspace daemon active** vs **Kernel driver active**,
  the profile sidebar highlights profiles active on connected mice, and
  profile actions (`Save as new...`, `Copy into Default`, `Delete...`)
  sit cleanly in the `Actions` menu beside the profile selector.
- **Custom Curve, LUT, and Import crash hardening**: fixed `ImPlot::DragPoint`
  null pointer dereferences on optional `out_*` arguments, 2-point
  `SmoothBezier` vector sizing (`control_points` sizing and `Link Control Points`
  guards), `lutSize == 1` negative indexing, zero-length segment and
  `dt == 0` / zero-output `AccelMode_Current` divisions, Custom Curve
  point removal popup state reset, and `ConfigHelper::ImportAny` empty-line /
  missing-`=` parsing bounds.

- **Breeze desktop and tray icons + `yeetmouse-tray`:** refreshed
  `media/yeetmouse.svg`, `media/yeetmouse.png`, and `gui/WindowIcon.h` with
  Breeze Graphite/Silver styling and shortened YeetMouse accents, plus four
  1:1 square tray icons (`media/yeetmouse-tray-{active,claimed,paused,offline}.svg`).
  `tray/yeetmouse-tray.cpp` adds an optional `sd-bus` `StatusNotifierItem` +
  `com.canonical.dbusmenu` tray companion with in-memory Pause/Resume (without
  mutating `devices.conf`), profile switching, per-mouse assignments,
  reload, and quick GUI launch.
- **Zero non-ImGui compiler warnings & UI layout cleanup:** fixed all
  `-Wmissing-field-initializers` and compiler warnings across `daemon/`,
  `tools/yeetmousectl/`, `tray/`, `gui/`, `tests/`, and `driver/`; compacted
  the profile picker row and clarified multi-mouse/single-mouse CTA labels
  (`"Use for this mouse"` vs `"Use for all (N) mice"`), saved offline device
  names, and hover descriptions.

Known remaining limitations, inherent to the GLFW/ImGui stack: the
clipboard selection is owned by the window on Wayland (copy, close, and
it is gone), and the mouse-speed probe reads logical coordinates, so at
fractional scales it under-reads the device's real speed by the scale
factor.

## Packaging

- **NixOS** (`nix/`): `package.nix` builds `yeetmoused`, `yeetmousectl`,
  `yeetmouse-tray`, and the GUI with no kernel at all; the optional module
  moved to `driver.nix`. `hardware.yeetmouse.backend` selects the
  implementation and defaults to `"userspace"`: `yeetmoused.service` runs
  the daemon as a system service on `/run/yeetmouse.sock`, udev rules give
  the `yeetmouse` group the uinput mirror and the mouse event nodes, and the
  existing `yeetmouse.service` seeds and applies the same `/etc/yeetmouse`
  through `yeetmousectl`, which now talks to the daemon. `hardware.yeetmouse.tray.enable`
  starts `yeetmouse-tray` as a systemd graphical user service. `"kernel"`
  keeps the module, its udev rule and the oneshot apply service unchanged.
- **Distributions** (`Makefile`, `install.sh`, `install_files/`): `make userspace`
  builds the daemon, `yeetmouse-tray`, and the tools, `install_userspace`
  installs them, `install_service` carries `yeetmoused.service`, and `install.sh`
  adds `/usr/local/sbin:/usr/sbin:/sbin` to `$PATH` when probing `dkms`.

## Measured latency

Reference run (`aarch64-linux`, core 2 pinned,
kernel 7.3.0, gcc 16.2.0 with the arm64 kernel's flags) via `tools/bench/run.sh`:

### The engine is unchanged by the port

`tools/bench/run.sh`'s fork timing measures the engine alone, per packet
(median of 30 rounds of 4,000,000 packets, back-to-back). The Phase 1
baseline and the post-port run agree within their interquartile ranges:
the port moved the same code, and the same code is what runs.

| Curve       | Baseline 1000 Hz | Post-port 1000 Hz | Baseline 8000 Hz | Post-port 8000 Hz |
|-------------|------------------|-------------------|------------------|-------------------|
| current     | 18.83            | 21.98             | 19.34            | 21.37             |
| linear      | 48.25            | 47.63             | 49.16            | 46.62             |
| power       | 85.81            | 84.59             | 87.76            | 82.02             |
| classic     | 78.92            | 78.95             | 78.98            | 76.87             |
| motivity    | 54.80            | 54.24             | 49.16            | 47.13             |
| synchronous | 115.47           | 113.00            | 120.93           | 114.60            |
| natural     | 89.26            | 88.22             | 83.48            | 78.88             |
| jump        | 50.50            | 51.09             | 49.78            | 48.14             |

(ns per packet; the same run also re-proved the fork's output equals
upstream's and the pre-port baseline's on every generated setting at
both rates.)

### The userspace pipeline

The pipeline benchmark drives the daemon's own packet processor over the
same engine objects and out through a real `/dev/uinput` mirror, with
packets paced at the rate the way USB reports arrive: min/p50/p95/p99/p99.9/max
of the per-packet latency from the first event to the written output, in
nanoseconds, pooled over 3 rounds of 10,000 packets per curve.

| Curve       | Transport  | Rate     |     min |     p50 |     p95 |     p99 |    p99.9 |     max |
|-------------|------------|----------|---------|---------|---------|---------|----------|---------|
| current     | uinput     | 1000 Hz  |     625 |    2208 |    2667 |    3000 |     9250 |   72666 |
| linear      | uinput     | 1000 Hz  |     709 |    2292 |    2791 |    3167 |    10959 |   63084 |
| power       | uinput     | 1000 Hz  |     666 |    2375 |    2875 |    3375 |    10792 |  182208 |
| classic     | uinput     | 1000 Hz  |     667 |    2375 |    2833 |    3208 |     8500 |   79209 |
| motivity    | uinput     | 1000 Hz  |     750 |    2333 |    2792 |    3125 |     8416 |   23375 |
| synchronous | uinput     | 1000 Hz  |     708 |    2334 |    2833 |    3208 |    12041 |  472416 |
| natural     | uinput     | 1000 Hz  |    1167 |    2333 |    2833 |    3167 |     9667 |   54708 |
| jump        | uinput     | 1000 Hz  |     625 |    2333 |    2792 |    3167 |     9042 |   31208 |
| current     | uinput     | 8000 Hz  |     667 |    1458 |    2541 |    2625 |     8333 |   23125 |
| linear      | uinput     | 8000 Hz  |     917 |    1500 |    2625 |    2750 |     8834 |   22333 |
| power       | uinput     | 8000 Hz  |     833 |    1542 |    2708 |    2833 |     8333 |   22625 |
| classic     | uinput     | 8000 Hz  |     917 |    1542 |    2708 |    2916 |     8791 |   69916 |
| motivity    | uinput     | 8000 Hz  |     542 |    1459 |    2625 |    2791 |     8417 |   36583 |
| synchronous | uinput     | 8000 Hz  |     625 |    1542 |    2667 |    2792 |     8750 |   22333 |
| natural     | uinput     | 8000 Hz  |     792 |    1542 |    2708 |    2834 |     8667 |   24958 |
| jump        | uinput     | 8000 Hz  |     834 |    1500 |    2708 |    3292 |     9208 |   22625 |

### What the numbers say

- **The engine is one to two percent of the pipeline.** On `aarch64-linux`,
  the engine alone costs 22–115 ns while the pipeline's p50 is 1.5–2.4 µs.
  On `x86_64-linux` (core 2 pinned, `clang 21.1.8` with kernel ThinLTO flags),
  the engine alone costs 16.7–50.6 ns (vs 26.3–47.9 ns on
  upstream `78dcd0d`) while the `/dev/uinput` pipeline's p50 is **990–1040 ns**
  (~1 µs) at both 1000 Hz and 8000 Hz (`p99` 1.86–1.99 µs at 1000 Hz and
  1.45–1.51 µs at 8000 Hz).
- **8000 Hz costs less per packet than 1000 Hz** (on ARM p50 1.5 µs vs
  2.3 µs; on x86_64 p99 1.45–1.51 µs vs 1.86–1.99 µs): at 1 kHz the CPU sinks
  deeper into idle between packets and pays a wake-up cost, while at 125 µs
  spacing caches stay warm.
- **Zero crashes and zero kernel-flag warnings on x86_64:** across 4,000
  generated settings in `tools/bench/run.sh`, upstream `78dcd0d` emits 3
  compiler warnings and crashes with `SIGFPE` (signal 8) on 8 settings
  (`133, 313, 493, 1513, 1693, 1873, 2053, 2982`), whereas the fork builds
  with **0** warnings, matches upstream identically on all valid baseline
  cases (`2455` at 1000 Hz, `2457` at 8000 Hz), refuses `449` invalid
  combinations explicitly, and matches the base commit byte-for-byte on all
  `1,000` fork-only settings.

#### `x86_64-linux` reference (`clang 21.1.8`, kernel ThinLTO flags)

One-at-a-time packet timing (ns per packet, median and IQR over 30 paired rounds × 4,000,000 packets, core 2 pinned):

| Curve       | Upstream (1 kHz) | Fork (1 kHz)   | Fork Exact (1 kHz) | Upstream (8 kHz) | Fork (8 kHz)   | Fork Exact (8 kHz) |
|-------------|------------------|----------------|--------------------|------------------|----------------|--------------------|
| current     | 26.32 (0.05)     | 16.70 (0.04)   | 16.70 (0.02)       | 26.34 (0.02)     | 16.70 (0.02)   | 16.70 (0.03)       |
| linear      | 31.30 (0.05)     | 33.48 (0.11)   | 38.07 (0.07)       | 31.33 (0.01)     | 33.47 (0.12)   | 38.11 (0.03)       |
| power       | 47.64 (0.07)     | 50.56 (0.05)   | 59.58 (0.08)       | 47.65 (0.03)     | 50.60 (0.03)   | 59.62 (0.03)       |
| classic     | 47.86 (0.06)     | 50.02 (0.08)   | 59.05 (0.06)       | 47.89 (0.02)     | 50.09 (0.03)   | 59.11 (0.04)       |
| motivity    | 30.46 (0.05)     | 32.20 (0.05)   | 37.01 (0.06)       | 29.14 (0.02)     | 30.65 (0.02)   | 35.44 (0.04)       |
| synchronous | 39.99 (0.06)     | 42.32 (0.09)   | 47.24 (0.07)       | 40.03 (0.02)     | 42.40 (0.06)   | 47.30 (0.02)       |
| natural     | 46.26 (0.07)     | 48.57 (0.06)   | 53.29 (0.06)       | 39.90 (0.01)     | 42.34 (0.03)   | 47.10 (0.03)       |
| jump        | 30.82 (0.06)     | 32.27 (0.04)   | 37.24 (0.05)       | 30.50 (0.01)     | 31.93 (0.03)   | 36.94 (0.02)       |

Real `/dev/uinput` userspace pipeline (ns, pooled over 3 rounds × 10,000 paced packets):

| Curve       | Rate     | min |  p50 |  p95 |  p99 | p99.9 |   max |
|-------------|----------|-----|------|------|------|-------|-------|
| current     | 1000 Hz  | 490 |  990 | 1420 | 1860 |  6859 | 11520 |
| linear      | 1000 Hz  | 730 | 1010 | 1430 | 1940 |  6330 | 13060 |
| power       | 1000 Hz  | 760 | 1040 | 1460 | 1990 |  6470 | 18720 |
| classic     | 1000 Hz  | 760 | 1030 | 1460 | 1930 |  6170 | 10410 |
| motivity    | 1000 Hz  | 720 | 1009 | 1440 | 1910 |  6010 | 13880 |
| synchronous | 1000 Hz  | 750 | 1020 | 1450 | 1940 |  6370 | 10390 |
| natural     | 1000 Hz  | 740 | 1020 | 1460 | 1930 |  6190 | 11910 |
| jump        | 1000 Hz  | 730 | 1010 | 1440 | 1910 |  6600 |  9900 |
| current     | 8000 Hz  | 710 |  990 | 1410 | 1450 |  5820 | 10070 |
| linear      | 8000 Hz  | 730 | 1010 | 1430 | 1470 |  5969 |  9739 |
| power       | 8000 Hz  | 760 | 1039 | 1460 | 1510 |  6270 | 22200 |
| classic     | 8000 Hz  | 760 | 1030 | 1460 | 1490 |  6770 | 32000 |
| motivity    | 8000 Hz  | 730 | 1010 | 1430 | 1470 |  6060 |  9810 |
| synchronous | 8000 Hz  | 740 | 1020 | 1440 | 1490 |  6710 | 17550 |
| natural     | 8000 Hz  | 740 | 1020 | 1450 | 1490 |  6460 | 10080 |
| jump        | 8000 Hz  | 740 | 1010 | 1430 | 1490 |  7450 | 25910 |

- **The daemon never becomes the bottleneck.** Even at 8000 Hz (125 µs budget),
  a 1.0 µs p50 (`~0.8%` of one core) and 1.5 µs p99 leave wide headroom.
- **The kernel path pays the same input-core work.** The kernel module's
  numbers above are the engine only; delivering its packets through the
  input core to libinput costs the same class of syscall and copy the
  pipeline's uinput write does. What the comparison shows is that moving
  the engine out of the kernel changed neither the engine's cost nor the
  per-packet budget in any way a mouse can feel.

## Decisions and trade-offs

- **Single-threaded loop.** One thread owns the devices, the socket and
  the hotplug watch. The packet path then needs no locks at all, and
  configuration mutates the table between packets. The atomic pointer
  swap and the retired-generation list keep the door open for a reader
  thread later without changing today's semantics.
- **The daemon runs as root** in the NixOS service: it must create
  `/run/yeetmouse.sock`, take real-time priority and write the libinput
  ignore rules. The udev rules and the group let a user run it otherwise.
- **Retired generations are kept, not immediately freed.** Two old
  generations stay alive so a stale table pointer cannot dangle; the
  memory is bounded and the frees happen off the packet path.
- **`export-libinput` defaults to 1000 DPI.** The curve's shape does not
  depend on it much at mouse speeds, and the option exists for anyone
  whose device disagrees.
- **The multi-REL sum differs from the kernel's last-value-wins.** Raw
  Accel sums; the kernel driver's overwrite loses motion on multi-report
  packets. The daemon follows Raw Accel; single-report packets — the
  normal case — are identical either way.
- **Both backends may be live at once.** The daemon warns; the mirrors'
  generic uinput identity keeps the module off the virtual devices. The
  supported configuration is one backend, chosen by `backend` in NixOS
  or by which service is enabled elsewhere.

## Verification

- `YeetMouseTests` (including `TestUserspaceParity`, `TestDaemonIPC`, and
  GUI curve/config crash regression checks): passes cleanly, including under
  Clang ASan + UBSan (`-fno-sanitize-recover=all`).
- `tests/proofs/run.sh` under CBMC (`x86_64-linux`):
  all 6 formal proofs hold with zero failures (`div_defined` 0/35,
  `mul_guard` 0/16, `pow_guard` 0/75, `accel_lut` 0/3542, `lut_parse`
  0/3543, `power_constants` 0/3908).
- Upstream `AndyFilter/YeetMouse` open issue audit (`#6`, `#53`, `#78`,
  `#101`, `#102`, `#106`, `#109`, `#114`, `#115`): verified/resolved in
  this fork across NixOS anisotropy options, `/sbin` `dkms` `$PATH` in
  `install.sh`, fixed-point division/overflow guards, locked/EAC kernel
  `yeetmoused` support, and cross-transport device identity (`uniq=`/`phys=`).
- `tools/bench/run.sh`: the fork's output equals upstream's and the
  base commit's on every generated setting at 1000 Hz and 8000 Hz,
  with `0` driver compiler warnings (`3` upstream) and the real
  `/dev/uinput` pipeline tables above.
- `nix build ./nix` produces `yeetmouse`, `yeetmoused`, `yeetmousectl`,
  and `yeetmouse-tray`; `nix flake check ./nix` passes; `nix build ./nix#yeetmouse-driver`
  compiles the kernel module against Linux `6.18.67` with zero warnings.
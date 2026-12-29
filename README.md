# hyprland-jit

A slop patch for **Hyprland 0.57.2** on Linux. Traditionally, hyprland preforms renders
aot at the start of each frame. This is fine for 90% of workloads, but on my personal
device, i much prefer seeing inputs as fast as possible. This fork moves rendering into
a timing window where it'll finish just in time of making the next commit window, allowing
for much more same frame inputs and preventing waits of around 33ms on my 60hz display. The
buffer algos used are incredibly niave and horrible, i haven't taken any time to tune them.

I also experimented with some aot rendering where composition would happen at the start of the
frame, but would stay uncommitted to the kernel until we could be sure we won't have time to
process another input. This processing would just send the input to whatever processes were
registered to take it and redraw segements that have changed. This went well, but had limited 
gains over doing jit (also introduced scrolling inconsistencies) so i've kept this version.

Tested on a Aurora NixOS with an m5 Apple macbook air 13. btw the internal display has a 1.5ms 
window that the drm atomic commit must be submitted before. The aurora maintainers noted this
about external displays, but i couldn't find a reference of this for the internal. Anyway, this
patch has worked wonders on making the 60hz screen nicer to interact with, it feels much closer 
or identical to macos. If only the linux pipelines were so well integrated.

## NixOS

Add this input to the system flake and include it in the outputs arguments:

```nix
inputs.hyprland-jit.url = "github:yawnbo/hyprland-jit";
```

Add `hyprland-jit.nixosModules.default` to the host's `modules` list. Keep
`programs.hyprland.enable = true;`. Replace any existing explicit
`programs.hyprland.package` assignment rather than defining it twice.
The module only selects the package. Commit the generated flake.lock.
Build the system before switching and log out and back in to run the new binary.
Remove the module to return to the distribution package.

For a custom package or another Linux distribution with Nix, use
`hyprland-jit.lib.patchHyprland pkgs.hyprland` instead. The flake has no
Nixpkgs input of its own. It rejects other versions rather than silently
applying the patch to a different scheduler. For a manual build, apply
`git apply /path/to/jit.patch` to upstream tag `v0.57.2` before building normally.

## Settings

Conservative scheduling is the default. No launcher or environment variable
is needed. Check the running binary or switch temporarily:

```sh
hyprctl getoption render:jit_profile
hyprctl eval 'hl.config({render={jit_profile=0}})'  # upstream scheduling
hyprctl eval 'hl.config({render={jit_profile=1}})'  # conservative JIT
```

For a persistent setting put the corresponding `hl.config(...)` call in
hyprland.lua. Profiles: 0 upstream scheduling, 1 conservative, 2 balanced,
3 aggressive. Higher profiles leave less time to render. The scheduler
falls back to ordinary rendering for fullscreen, VRR, mirroring, direct
scanout, tearing, async commits, upstream new render scheduling, or when
there isn't enough time to defer. It needs stable hardware presentation
timestamps and a sufficiently long refresh period.

`render:jit_gpu` includes GPU fence readiness when available. With GPU timing,
`render:jit_tail` accounts for recurring expensive frames and
`render:jit_calibrate` learns the display margin. All three default to true.
Initial calibration can intentionally miss refreshes. The only persistent
scheduler state is a pair of timing bounds per mode under
`$XDG_CACHE_HOME/hypr-jit` (default `~/.cache/hypr-jit`). Filenames encode the
connector and display description; treat these files as local to the machine.

## Tests

Run `bash tests/run.sh` with Git and a C++23 compiler. These are synthetic
checks of deadlines, backoff, calibration, mode changes and cache handling.
They do not measure end-to-end input latency.

Based on [Hyprland](https://github.com/hyprwm/Hyprland/tree/v0.57.2),
commit `11cbc6c577b84ffb1edf4df3fc5b6128c3ae6947`. See [LICENSE](LICENSE).

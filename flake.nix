{
  description = "Just-in-time frame scheduling for Hyprland 0.57.2";

  outputs = { self }: {
    lib.patchHyprland = hyprland:
      if hyprland.version != "0.57.2" then
        throw "hyprland-jit requires Hyprland 0.57.2, got ${hyprland.version}"
      else hyprland.overrideAttrs (old: {
        patches = (old.patches or [ ]) ++ [ ./jit.patch ];
      });

    nixosModules.default = { pkgs, ... }: {
      programs.hyprland.package = self.lib.patchHyprland pkgs.hyprland;
    };
  };
}

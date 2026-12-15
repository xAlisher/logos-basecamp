{
  description = "Prototype stubs for RLN membership notifications (docs/experiments/NOTIFICATIONS.md): a core module whose state Basecamp shows, and a second app answering rln.membership.get";

  inputs = {
    # The intents_module this Basecamp ships (logos-basecamp flake.lock), and the
    # module builder it builds with, so the stubs bind its contract exactly.
    logos-intents-module.url = "github:logos-co/logos-intents-module/76b1901b9dd6d76991ba58c1bdae78708354a8b8";
  };

  outputs = { self, logos-intents-module, ... }:
    let
      builder = logos-intents-module.inputs.logos-module-builder;
      flakeInputs = { logos-module-builder = builder; inherit logos-intents-module; };
      stub = builder.lib.mkLogosModule {
        src = ./rln_notify_stub;
        configFile = ./rln_notify_stub/metadata.json;
        inherit flakeInputs;
      };
      keycard = builder.lib.mkLogosQmlModule {
        src = ./keycard_membership_stub;
        configFile = ./keycard_membership_stub/metadata.json;
        inherit flakeInputs;
      };
    in {
      packages.x86_64-linux = {
        rln-notify-stub = stub.packages.x86_64-linux.install-portable;
        rln-notify-stub-lgx = stub.packages.x86_64-linux.lgx-portable;
        keycard-membership-stub = keycard.packages.x86_64-linux.install-portable;
        keycard-membership-stub-lgx = keycard.packages.x86_64-linux.lgx-portable;
      };
    };
}

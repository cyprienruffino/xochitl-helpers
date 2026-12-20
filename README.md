# xochitl-helpers

A [xovi](https://github.com/asivery/xovi) extension for the reMarkable Paper
Pro family that adds helpers to xochitl's QML, for AppLoad apps
(`import XochitlHelpers`):

- `Transforms`: QTransform values, which QML can't create, e.g. to map the
  pen with xochitl's own pen surface (`PenInputSurface.setTransform()`), for
  native ink;
- `Inspector`: describes any QObject (its classes, properties, methods), to
  explore xochitl's QML;
- `Logging`: switches Qt logging categories on and off while xochitl runs.

reChords, reScoreable and Dice use it for native ink.

## Installing

With [reNix](https://github.com/cyprienruffino/reNix), which builds it from
`package.nix` against the tablet's Qt version. In your config's flake inputs:

```nix
xochitl-helpers = { url = "github:cyprienruffino/xochitl-helpers"; flake = false; };
```

and in its home-manager configuration:

```nix
remarkable.xovi.extensions.xochitl-helpers.src = inputs.xochitl-helpers;
```

xovi loads extensions when xochitl starts: after installing or updating it,
run `~/xovi/start`.

It was called rm-sdk (QML module `RmSdk`) until 2026-12-20.

## Licence

MIT: see [LICENSE](LICENSE).

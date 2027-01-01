# xochitl-helpers

Helpers for [AppLoad](https://github.com/asivery/rm-appload) apps on the
reMarkable Paper Pro and Paper Pro Move, and a xovi extension that lets
apps write with the pen as fast as in a notebook.

## For users: the xovi extension

Some apps ([Dice & Life](https://github.com/cyprienruffino/remarkable-dice),
[reChords](https://github.com/cyprienruffino/reChords)...) write at the
pen's native speed when this extension is installed. Without it, they
still work, drawn more slowly.

You need a tablet in developer mode, with
[xovi](https://github.com/asivery/xovi). The easiest way to get it is
[Vellum](https://github.com/vellum-dev/vellum-cli): `vellum add xovi`.

Then, from a PC, with the tablet connected over USB (or use its Wi-Fi
address instead of `10.11.99.1`):

```sh
curl -L https://github.com/cyprienruffino/xochitl-helpers/releases/latest/download/xochitl-helpers.so | ssh root@10.11.99.1 'cd /home/root/xovi/extensions.d && cat > .xochitl-helpers.so && mv .xochitl-helpers.so xochitl-helpers.so'
```

and restart xovi on the tablet with `~/xovi/start` (or reboot and start it
as usual). This restarts xochitl, closing what's open. SSH asks for the
tablet's password, shown in Settings, on the *Copyrights and licenses*
page.

- **Update**: run the same command, then restart xovi.
- **Uninstall**: `ssh root@10.11.99.1 rm /home/root/xovi/extensions.d/xochitl-helpers.so`, then restart xovi.

### With reNix

If you use [reNix](https://github.com/cyprienruffino/reNix), add the repo
to your configuration's flake inputs:

```nix
xochitl-helpers = { url = "github:cyprienruffino/xochitl-helpers"; flake = false; };
```

and the extension to its home-manager configuration:

```nix
remarkable.xovi.extensions.xochitl-helpers.src = inputs.xochitl-helpers;
```

## For app developers

- **Native ink** ([docs/native-ink.md](docs/native-ink.md)): write with
  xochitl's own pen pipeline, `qml/NativeInk.qml` and
  `backend/pen_strokes.h`.
- **Sharing over Wi-Fi** ([docs/http-share.md](docs/http-share.md)): serve
  an app's files to browsers, `backend/http_share.h`.
- **Importing into the library** ([docs/library.md](docs/library.md)): add
  PDFs and EPUBs to My files, `qml/Library.qml`.
- **AppLoad's protocol** for backends, `backend/appload.h`.
- **The xovi extension**'s QML helpers ([docs/extension.md](docs/extension.md)).
- **rm-input** (`rm-input/`): simulates touches, pen strokes and keys, for
  testing.

To add them to an app (a git submodule, CMake, the `.qrc`), see
[docs/using.md](docs/using.md).

## Licence

MIT: see [LICENSE](LICENSE).

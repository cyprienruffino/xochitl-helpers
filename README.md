# xochitl-helpers

Building blocks for [AppLoad](https://github.com/asivery/rm-appload) apps
on the reMarkable Paper Pro and Paper Pro Move:

- [extension/](extension): a xovi extension with helpers for xochitl's QML;
- [qml/](qml): QML components for an app's frontend: native ink
  (`NativeInk.qml`), importing files into the library (`Library.qml`);
- [backend/](backend): header-only C++ for an app's backend: AppLoad's
  protocol (`appload.h`), the pen's strokes (`pen_strokes.h`), sharing files
  over Wi-Fi (`http_share.h`);
- [rm-input/](rm-input): simulates touches, pen strokes and keys, for
  testing ([remarkable-appload-devtools](https://github.com/cyprienruffino/remarkable-appload-devtools)'
  `rm-input` drives it from a PC).

## Using them in an app

Add this repo as a git submodule, which pins the version the app uses:

```sh
git submodule add https://github.com/cyprienruffino/xochitl-helpers.git
```

In the app's `CMakeLists.txt`, for the backend's headers:

```cmake
add_subdirectory(xochitl-helpers)
target_link_libraries(entry PRIVATE XochitlHelpers::backend)
```

And in its `application.qrc`, each QML component it uses, beside its own
`ui/` files (so `main.qml` uses `NativeInk { }` as if it were its own):

```xml
<file alias="ui/NativeInk.qml">xochitl-helpers/qml/NativeInk.qml</file>
```

The backend's headers also build for a PC, Linux or macOS, to run the app
there with remarkable-appload-devtools' `appload-run`. On macOS, which has
no `SOCK_SEQPACKET` Unix sockets, `appload.h` carries AppLoad's messages
over a stream socket, as `appload-run` does there; `pen_strokes.h` finds no
digitizer but still replays recorded events.

Nix then needs the app's source with its submodules: the flake input
`git+https://github.com/you/app?submodules=1`. `git submodule update
--remote` moves an app to the latest helpers.

## The xovi extension

A [xovi](https://github.com/asivery/xovi) extension for the reMarkable Paper
Pro family that adds helpers to xochitl's QML, for AppLoad apps
(`import XochitlHelpers`):

- `Transforms`: QTransform values, which QML can't create, e.g. to map the
  pen with xochitl's own pen surface (`PenInputSurface.setTransform()`), for
  native ink;
- `Inspector`: describes any QObject (its classes, properties, methods), to
  explore xochitl's QML;
- `Logging`: switches Qt logging categories on and off while xochitl runs.


### Installing the extension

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

## Native ink

[`qml/NativeInk.qml`](qml/NativeInk.qml) lets apps write with the pen as fast as
in a notebook, using xochitl's own pen pipeline (`PenInputSurface` and
`ScenePenInputHandler`, which AppLoad apps can create). It needs the xovi
extension (above), and falls back to drawing with the mouse elsewhere, e.g. in
remarkable-appload-devtools' `appload-run`.

xochitl draws the ink live but doesn't give the strokes to apps, so the app's
backend records them from the digitizer with [`backend/pen_strokes.h`](backend/pen_strokes.h)
and passes them to `NativeInk.addScreenStroke()`, which keeps and draws them;
the eraser end erases the ink it passes over.
[Dice & Life](https://github.com/cyprienruffino/remarkable-dice)'s match
tracker (its notes) is a complete example. `pen_strokes.h` maps the pen to the
tablet's own screen, Paper Pro or Move, unless given a size.

Without the extension, `NativeInk` falls back to the pen as a mouse, which
draws too: the app must then drop the backend's strokes, or each is drawn
twice. Check once whether the extension is there:

```qml
readonly property bool nativeInk: {
    try {
        Qt.createQmlObject("import XochitlHelpers; import QtQml; QtObject {}", root).destroy()
        return true
    } catch (e) {
        return false
    }
}
```

What it took, for the curious: xochitl's pen manager only routes the pen to
input surfaces on its main window item (the one with a `penInput` property),
so `NativeInk` puts its surface there, over itself, instead of inside AppLoad's
window, where the manager finds no area to draw in and hands the pen to the UI
as a mouse. The surface and handler also need `setTransform()` with real
`QTransform`s, which is why the extension exists. `Logging.setFilterRules()`
with `rm.peninput`, `rm.digitizer` and `rm.stroke` shows the whole pipeline.

## Sharing over Wi-Fi

[`backend/http_share.h`](backend/http_share.h) serves an app's files to browsers on
the same Wi-Fi, from the backend: a small HTTP server on plain sockets (no
Qt), polled with AppLoad's socket, answering each request at once through a
handler of yours. It comes with the tablet's Wi-Fi address (for the URL to
show) and a zip writer, to download everything at once.

```cpp
#include "http_share.h"

share::Server server;
const std::string url = server.start([](const std::string &path, const std::string &query) {
    if (path == "/") {
        return share::Server::Response { "200 OK", "text/html; charset=utf-8", "<h1>Hello</h1>" };
    }
    return share::Server::Response { "404 Not Found", "text/plain", "Not found" };
});
// url: "http://192.168.1.42:8080" (8081 or 8082 if taken), "" if it couldn't listen

// In the backend's poll loop, beside AppLoad's socket (poll skips the -1 of a stopped server):
pollfd fds[2] = { { appload.fd(), POLLIN, 0 }, { server.fd(), POLLIN, 0 } };
poll(fds, 2, -1);
if (fds[1].revents & POLLIN) {
    server.accept();
}
```

A `Response` can set `filename` for the browser to save it rather than show
it. Keep the handler's paths inside the app's folder: Dice & Life's serves `/file/<path>` only for paths under
`~/.local/share/dice`, and a page drawn by the browser from a JSON
endpoint. Tell users to type the `http://`: without it, browsers try `https://`.

## Importing files into the library

[`qml/Library.qml`](qml/Library.qml) imports PDFs and EPUBs from the tablet's
filesystem into My files (or a folder), and they appear right away, without
restarting xochitl. It needs nothing but xochitl: it calls xochitl's own
`DocumentImporter` (QML module `xofm.libs.library`), which handles dropped
files.

```qml
Library {
    id: library
    onImported: (documentId, name) => console.log("imported", name, documentId)
    onFailed: path => console.log("couldn't import", path)
}
// library.importFiles(["/home/root/some.pdf"])     // "" or no folder id: My files
```

A document's original file stays in xochitl's folder, at
`library.documentFile(documentId, "pdf")`, for the backend to read. The ink
written on it is stored separately: there's no on-tablet way yet to export a
PDF with the ink drawn in (xochitl's `PlatformHelpers.exportFile()` is
desktop-only, and its export menu only targets the cloud and integrations).
Adding files to xochitl's folder directly only shows them after a restart.

## Licence

MIT: see [LICENSE](LICENSE).

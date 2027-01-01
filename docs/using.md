# Using xochitl-helpers in an app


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
there with reNix-devtools' `appload-run`. On macOS, which has
no `SOCK_SEQPACKET` Unix sockets, `appload.h` carries AppLoad's messages
over a stream socket, as `appload-run` does there; `pen_strokes.h` finds no
digitizer but still replays recorded events.

Nix then needs the app's source with its submodules: the flake input
`git+https://github.com/you/app?submodules=1`. `git submodule update
--remote` moves an app to the latest helpers.


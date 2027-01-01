# Native ink

[`qml/NativeInk.qml`](../qml/NativeInk.qml) lets apps write with the pen as fast as
in a notebook, using xochitl's own pen pipeline (`PenInputSurface` and
`ScenePenInputHandler`, which AppLoad apps can create). It needs the xovi
extension ([extension.md](extension.md)), and falls back to drawing with the mouse elsewhere, e.g. in
reNix-devtools' `appload-run`.

xochitl draws the ink live but doesn't give the strokes to apps, so the app's
backend records them from the digitizer with [`backend/pen_strokes.h`](../backend/pen_strokes.h)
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


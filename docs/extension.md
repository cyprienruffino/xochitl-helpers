# The xovi extension

A [xovi](https://github.com/asivery/xovi) extension for the reMarkable Paper
Pro family that adds helpers to xochitl's QML, for AppLoad apps
(`import XochitlHelpers`):

- `Transforms`: QTransform values, which QML can't create, e.g. to map the
  pen with xochitl's own pen surface (`PenInputSurface.setTransform()`), for
  native ink;
- `Inspector`: describes any QObject (its classes, properties, methods), to
  explore xochitl's QML;
- `Logging`: switches Qt logging categories on and off while xochitl runs.



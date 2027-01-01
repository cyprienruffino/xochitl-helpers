# Importing files into the library

[`qml/Library.qml`](../qml/Library.qml) imports PDFs and EPUBs from the tablet's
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


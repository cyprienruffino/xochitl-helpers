# xochitl-helpers, for reNix (https://github.com/cyprienruffino/reNix), which calls it
# with callPackage: mkXoviExtension is reNix's builder of xovi extensions
# (against xochitl's Qt version). The result has $out/xochitl-helpers.so.
{ mkXoviExtension, ... }:

mkXoviExtension {
  pname = "xochitl-helpers";
  version = "0.4.0";
  src = ./extension;
}

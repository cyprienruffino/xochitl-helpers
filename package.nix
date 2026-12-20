# rm-sdk, for reNix (https://github.com/cyprienruffino/reNix), which calls it
# with callPackage: mkXoviExtension is reNix's builder of xovi extensions
# (against xochitl's Qt version). The result has $out/rm-sdk.so.
{ mkXoviExtension, ... }:

mkXoviExtension {
  pname = "rm-sdk";
  version = "0.4.0";
  src = ./src;
}

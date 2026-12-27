# legacy_chd: compressed disc images

`chd::Image` and `chd::open_disc` (`include/nue_legacy/chd/chd.hpp`): the disc images that MAME's tools write (`.chd`), as a disc of the module `disc` or as the tracks of a GD-ROM. A module of its own because it
brings a library with three decompressors, which nobody needs who keeps discs in another form.

Module `nue_legacy_chd`, option `NUE_WITH_LEGACY_CHD`, tests `nue_test_legacy_chd_*`. It names no console.

State: the header; nothing is written yet.

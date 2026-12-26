# Third-party code in the PSP modules (`src/legacy/psp`)

What the family shares (decoder, recompiler, sound voice, renderer, discs) is in [THIRD_PARTY_MIPS.md](THIRD_PARTY_MIPS.md).

## In the tree

Nothing yet.

## To be brought

Decided; the row moves to the table above, with what was taken, when the code is in the tree: in a `third_party/` folder of the module that uses it, or rewritten in C++ with its notice at the top of the file.

| Component | For | Origin | Licence |
|---|---|---|---|
| PortableKit: kernel, files, utilities, display lists, voice mixer, films, fonts, ad hoc network; the list of 567 imported functions | every module of the console; adapted to NUE's interfaces | [TeamGDB/PortableKit](https://github.com/TeamGDB/PortableKit) `33800c4060c53f3233e08f8ab2cc4590a0872063`, `src/`, `host/`, `configs/nids.csv`, **without** `host/crypto_keys_builtin.cpp`, `host/install/` and whatever else holds keys | MIT, PSPRecomp and PortableKit contributors |
| psprecomp: loader, scheduler, software rasteriser, tests | second source for the same | [sp00nznet/psprecomp](https://github.com/sp00nznet/psprecomp) `14749c1f9a94cecf55070d676ce80bc61cf49a5f`, **without** `tools/allegrexrecomp/crypto`, `keys.*` | MIT |
| names, numbers and structures of the system's functions | headers and tables | [pspdev/pspsdk](https://github.com/pspdev/pspsdk) `3534a9b29b160016cb6ac70f6e31a275ef0860a0`, `src/`, **without** `tools/PrxEncrypter` (GPL-3.0) | BSD, three clauses |

## Read, not copied

PPSSPP `29f0a23d` (GPL-2.0-or-later) and JPCSP `00ac4d6d` (GPL-3.0): behaviour. uofw `f7b06231`: its licence is permissive, its content is Sony's kernel decompiled; not used as a source.

## For the owner to look at

1. **Encrypted executables.** Retail files are encrypted with the console's keys. NUE takes a decrypted file and names an encrypted one; it has no key and no decrypter. Pending: whether a tool may decrypt with a keys file that the user
   provides (psprecomp's code for it is MIT and has no keys).
2. **Saves.** They are kept as plain files. Exchanging them with a real PSP needs fixed keys of the console: pending.
3. **`jessicanataliagta/PSPRecomp`, `profiles/vcs/`** holds translated code of a commercial game: never to be brought. The framework around it is what PortableKit continues.
4. **Fonts.** Sony's are firmware. PPSSPP's replacements sit in a GPL repository without a licence of their own. The layer draws with a font that the host gives.
5. **pspautotests** has no licence: read from a checkout only.
6. **H.264 and AAC** are covered by patents apart from any licence of the code.

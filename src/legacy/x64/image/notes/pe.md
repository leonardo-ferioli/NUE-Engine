# PE images: Xbox One titles, Windows programs

Read by `image/pe.cpp` (headers and the loader's tables), `image/pdata.cpp` (functions) and `image/frame_handler.cpp` (what the exception tables name). The result is the `Image` of `image.h`,
mapped for the address the file was linked for: nothing is relocated, no import is bound.

| Read | What becomes of it |
|---|---|
| Headers | PE32+ for x86-64 only. `preferred_base`; `relocatable` is false when the file says that its relocations are gone; the entry point, if it has one |
| Sections | mapped as Windows does: the place in the file rounded down to 512 bytes, the data up to the end of the last page, zeros behind it |
| Exports | by name; `#7` for one that only has an ordinal; `name=other.function`, without an address, for one that another library has |
| Imports, also those bound at the first call | the slot of each, the library, and the name or `#23` |
| Relocations | each 8-byte address that points into the image is a `PointerSlot`. The 4-byte ones of images below 4 GB are checked and give nothing |
| Thread-local storage | the callbacks go to `initializers`, the template to `tls_template` |
| `.pdata` | every entry. One that is chained to another, or refers to another in place of its own UNWIND_INFO, is a `fragment` of the function at the end of the chain |
| Exception tables | see below |

## Exception tables

| Handler | Functions it names | Resume points |
|---|---|---|
| `__C_specific_handler`, also `..._noexcept` | filters, blocks of a `__finally` | blocks of an `__except` |
| `__CxxFrameHandler`, `2`, `3` (FuncInfo `19930520` to `19930522`) | destructors, catch blocks | the addresses inside the function that a catch block loads with `lea reg, [rip + x]`; for a `try` inside a catch block, those inside the outer block too |
| `__CxxFrameHandler4` (compressed) | the same | those in the table, up to two for each catch block; of a block with none, those its code loads |

The import that the handler jumps to says which one it is. A handler that is linked into the program has no name, and neither have the wrappers that look at the stack cookie first
(`__GSHandlerCheck_EH` and its kin). Those are known by their data: a FuncInfo has its number, and the other two forms are taken when the data makes sense in them for more than half of the
functions that have the handler.

A function that `.pdata` does not have (a leaf: most destructors) is put into `initializers`, from where the analysis takes starts whose end nobody knows.

## Accepted and ignored

The directories of certificates, resources, debug data and load configuration; checksums and dates; the unwind codes, which only Microsoft's unwinder needs (package x64-unwind-msvc); types and
objects of catch blocks. A handler of another kind (one that only looks at the stack cookie, one of an assembler routine) names nothing that is missing here.

## Refused, with the reason and the place

Everything that points outside the image, tables that contradict themselves, functions that overlap, two imports in one slot. And what is sound, but not of this console:

- UNWIND_INFO of version 3, which some libraries of recent Windows have. The compilers of the console's years write 1 and 2.
- Images for other processors, 32-bit ones too.
- The console's packages (XVD), which are encrypted: the tool wants the PE file. `read_image` says that a package is neither PE nor ELF; it does not know its name.

## Where it differs from Windows' loader

- An image is not refused for its checksum, subsystem or signature, for the alignment of its data in the file, or for gaps between sections.
- Memory ends with the last section, also when the header says that the image is larger.
- Forwarded exports are not followed.

## What it cannot know

- A linked-in handler with a list of scopes or compressed tables, in a program where half of its functions or more have damaged data, is left alone, and nothing says so. Its catch blocks are
  functions all the same, since `.pdata` has them; the resume points are missing. `resume_points` in the configuration adds them.
- Where a function goes on after a catch block that gets the address in another way than `lea` relative to `rip`. None was seen (below).

## Tests

`nue_test_legacy_x64_image_pe` (`tests/legacy/x64/tool_tests/test_image_pe.cpp`), on every host that has the tool. It writes an image of six sections: imports by name, by ordinal and bound late,
exports of each kind, relocations, thread-local storage; functions in two and three pieces; all three kinds of handler, by name and by data, with a `try` inside a `catch`. Everything that is read is
compared, and the analysis takes it. Then 71 files with one mistake each, whose error has to name it; the file cut short at every kind of place; and some 35000 damaged ones (each byte of the tables in
three ways, 10000 files with several random changes): each has to give an error or an image that does not contradict itself.

On Windows the test also reads its own program: every function against `RtlLookupFunctionEntry`, every import against `GetProcAddress` and what Windows put into the slot, every relocated pointer
against memory, and the places where a `catch` and an `__except` went on when they ran against the resume points. These are clang's tables: a FuncInfo of version 3 and lists of scopes. Compressed
tables, late imports and functions in pieces are tested only on the image that the test writes.

What the reader takes for granted (which handlers have a name, that the data of a function never makes sense in two forms, that catch blocks load the address with `lea`) was looked up before, by a model
in Python, in the 4398 x86-64 images of a Windows installation: 5.3 million entries of `.pdata`, 101000 FuncInfo, 895000 compressed ones, 239000 catch blocks. All 250 catch blocks of version 3 that
return without such an address end in the call that throws again. That was the model and not this code, it is not part of CI, and no title of Xbox One was among them.

Not tested: that nothing is read outside the file or the image, other than by the checks in `Image::read` and by not crashing; no tool that watches memory runs in CI.

Sources: Microsoft's pages on the PE format and on x64 exception handling; for the compressed tables, Recomp-Framework `win64/tools/translator/eh4.py` and `discovery.py` (MIT): read, no code taken.

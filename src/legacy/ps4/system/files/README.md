# system/files

The files of a PlayStation 4 title over NUE's virtual file system: descriptors, directories, devices, asynchronous requests, `poll` and `select`, and the folders (`/app0`, `/data`,
`/savedata0`) that paths begin with. Every function has two names: `sceKernelOpen` returns a kernel error (`0x80020000` + errno), `open` returns -1 and sets errno. Structures and numbers
are FreeBSD 9's.

| file | what it has |
|---|---|
| `mounts` | which folder of the title is which place of NUE's: `SystemConfig::roots`, and `add_mount` and `remove_mount` for what comes and goes while the title runs |
| `paths` | a path of the title made clean, where it leads, what is there, and what `stat` says about it |
| `host` | what NUE has no word for, through `std::filesystem`: the right to write, times, free room |
| `file.hpp` | `File`: what a descriptor leads to. `regular`, `directory`, `devices` and `foreign` are the kinds of it |
| `descriptors` | the table of numbers |
| `open`, `transfer`, `names`, `status`, `control`, `locks`, `ready` | the functions by subject: opening and closing; reading and writing; making, removing and renaming; `stat`, `access`, `chmod`; `fcntl`, `dup`, `ioctl`; `flock`; `poll` and `select` |
| `aio_queue`, `aio` | the asynchronous requests: the line with its threads, and the functions |
| `events` | what event queues (`sync/`) hear of files: how much there is left to read, and what happens to them |
| `types.hpp`, `functions.hpp`, `exports.cpp` | the numbers and structures; the declarations; the tables, and what is put in `services()` |

## For the other parts of the system layer

- **Paths** that a title gives to another library (movies, fonts, save data icons): `services().resolve_path(path, for_writing, out)` answers a path of NUE's virtual file system.
- **Folders that come and go**, as save data does: `system::add_mount("/savedata0", "user:saves/1/CUSA00000/slot/", true)` in `files/mounts.hpp`. The second one may be a path of NUE's or a
  folder of this machine, and need not exist. `remove_mount` answers `kEBUSY` while the title has something open in it, unless it is told not to mind; what is open then stays open.
- **Things that are no files but have a descriptor**, as sockets do: `services().add_descriptor` gives a number for a `Descriptor`. `read`, `write`, `readv`, `writev`, `fcntl` (its
  `F_GETFL` and `F_SETFL`), `ioctl(FIONBIO)`, `dup`, `close`, `poll` and `select` reach its functions; `pread` and `lseek` answer `ESPIPE`. Several buffers become one read or one write.
  `Descriptor::close` is called once, when no number leads to the object and no call is inside it any more; it must not throw. After `remove_descriptor` it is not called.
  `Descriptor::poll` gets 1 and 4 for what is wanted and the longest time to wait; 8 and 16 are always told.

## Functions

`libkernel` and `libkernel_unity` have both names of everything, `libScePosix` the POSIX ones, `libkernel_psmkit` `access`, `chdir` and `lstat`.

| functions | state |
|---|---|
| `open`, `openat`, `creat`, `close`, `read`, `write`, `pread`, `pwrite`, `readv`, `writev`, `preadv`, `pwritev`, `lseek`, `ftruncate`, `fsync`, `fdatasync`, `sync` | implemented |
| `getdents`, `getdirentries`, `mkdir`, `rmdir`, `unlink`, `rename` | implemented |
| `stat`, `lstat`, `fstat`, `access`, `sceKernelCheckReachability`, `truncate`, `statfs`, `fstatfs`, `pathconf`, `fpathconf` | implemented |
| `chmod`, `fchmod`, `utimes`, `futimes` | implemented, as far as this machine keeps it; see below |
| `fcntl` (all commands but those about signals), `dup`, `dup2`, `isatty`, `flock` | implemented |
| `ioctl` | `FIONBIO`, `FIOASYNC`, `FIONREAD`, `FIOCLEX`, `FIONCLEX`, and the random numbers of `/dev/rng`; the others answer `ENOTTY` and are named in the log |
| `poll`, `select`, `pselect` | implemented |
| `sceKernelAioSubmitReadCommands`, `SubmitWriteCommands`, both `Multiple`; `PollRequest`, `WaitRequest`, `CancelRequest`, `DeleteRequest` and their plurals | implemented |
| `sceKernelAioInitializeImpl`, `InitializeParam`, `SetParam` | accepted: how many commands are worked on at once is `SystemConfig::io_threads` |
| `sceKernelSetFsstParam`; `chdir` | accepted: it is about a thread of the console's that is not needed here; the console refuses a title to change its folder, and so does this (`EPERM`) |
| `pipe`, `getcwd`, `fchdir`, `link`, `symlink`, `readlink`, `unlinkat`, `renameat`, `lutimes`, `chflags`, `fchflags`, `lchflags`, `chown`, `fchown`, `lchown`, `umask`, `getmntinfo`, `getfsstat`, `nmount`, `unmount`; `sceKernelOpenInternal`, `sceKernelLwfs...` | missing: a title that calls one stops with its name |

Devices: `null`, `zero`, `random`, `urandom`, `srandom`, `rng`, `console`, `stdin`, `stdout`, `stderr`, `fd/0` to `fd/2` and the `deci_...` of the development console, all in `/dev`. Any other
answers `ENOENT`, with a line in the log that names it. Descriptors 0 to 2 are the console: what a title writes there comes out in NUE's log line by line, with the tag `title`.

## Where it is not the console

Paths:

- `..` is taken back as text before anything is looked at: a folder that is missing before it is not noticed. No path gets out of the mounts, `..` above the top is the top.
- A relative path begins at `/app0`.
- Names ignore capitals, everywhere. The console's disk does as well, its packages do not; a title that has two names which differ only in capitals has one file here.
- A name that this machine cannot have (a backslash; on Windows also `<>:"|?*`, control characters, a dot or a space at the end) belongs to no file, and making one is `EINVAL`.
- The folder of a mount need not exist: it is empty until something is made in it.

What is told of a file:

- The mode of a new file is not kept. A file has 0666, 0444 when `chmod` took the owner's right to write away, and 0555 where nothing may be written; a folder has 0777. Everything else in
  a mode is ignored.
- There is one time, that of the last change. `utimes` sets it; the time of the last reading is not kept.
- The number of a file (inode) is made from its path. It is the same whenever the title runs, and another one after a rename. An open file that was renamed or removed keeps what was known
  of it.
- `statfs` tells the room of this machine's disk; the names of the file systems are made up.
- `read` of a folder in a package gives the records of `getdents`; the console gives those of the package's own format.

What happens to a file:

- What a folder holds is read once, when the title begins at its start: files that are made or removed afterwards do not show before it goes back there.
- Record locks (`fcntl`) belong to processes, and there is one: they never meet another. `flock` is real; a reader that wants to be alone lets its own lock go while it waits.
- Windows may refuse to rename over a file that is open.

Asynchronous requests:

- The request with the higher priority goes first, those of one priority as they came, and the commands of one request in their order. With more than one thread they run side by side.
- A command that has begun is finished; cancelling keeps those from beginning that have not. A request that lost one of its commands that way ends as aborted, the others as completed, also
  when a command failed: its result says why.
- A request that is deleted before its end is finished all the same.

Event queues hear of what the title itself does to a file, by whatever descriptor or path, and not of changes from outside. A file that was renamed goes on under its old name for them. That a folder has one folder more or less (`NOTE_LINK`) is told to who asks with `kevent`; `sceKernelAddFileEvent` refuses that bit.

`poll` and `select` ask what belongs to others one after the other: a single one wakes the title at once, among several it may take a millisecond for each. `pselect` does not look at its
signals.

Not checked against a console: that a cancelled command has the error `ECANCELED`, that deleting an unfinished request is allowed, and how `poll` counts descriptors that do not exist (here: each
as one that something happened to, as FreeBSD does).

## What the tests check

`tests/legacy/ps4/system/test_files.cpp` makes a folder on this machine and calls everything as a title does, by both names: what each function does and each of its errors, places beyond
4 GiB, names in another case, paths that try to leave the mounts, folders that may only be read, the layout of directory records on the disk and in packages, folders whose files are removed
while they are walked through, what `stat` says and what `chmod` and `utimes` change, numbers up to the last one, devices, the console in the log, mounts that come, are replaced and go, `mmap`
of a file, and eight threads on the same files. `test_aio.cpp` has what waits: requests in the order of their priority, cancelled before and after they began, waited for by several threads,
deleted too early; four thousand reads of which some are cancelled; descriptors of other parts, `poll`, `select` and `flock`; what an event queue is told of a file and of a folder. Where the order matters a file of the test's own holds the reads
back, so that it does not depend on how fast the machine is.

Nothing here has been tried with a title.

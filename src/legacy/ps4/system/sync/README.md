# system/sync

What the threads of a PlayStation 4 title tell each other with: the kernel's semaphores and event flags, POSIX semaphores, event queues, and `_umtx_op`, the one system call that FreeBSD's
thread library is made of. The flips, vertical blanks and ends of the graphics pipe that titles wait for arrive in event queues, through `add_event`, `delete_event` and `trigger_event` of the
bridge's services. All waiting is done with `threads/wait_queue.hpp`, so an exception, a suspension or a cancellation reaches a thread that waits here.

| file | what it has |
|---|---|
| `objects.hpp` | what semaphores and event flags share: handles, names, timeouts that are written back, the end of a wait told by whoever ends it |
| `semaphore`, `event_flag` | the kernel's objects |
| `posix_semaphore`, `named_semaphore` | `sem_t`, whose variable holds a pointer to the object; the ones `sem_open` finds by a name |
| `event_queue` | a queue: its events, timers, the order in which they are handed out. `queues.cpp` has the numbers of the queues, which are descriptors |
| `equeue_functions`, `kevent` | the two ways in: `sceKernel...Equeue` and FreeBSD's `kevent` |
| `descriptor_events.hpp` | what queues ask of descriptors, and what the files part gives them: `set_file_events`, how much is left to read, and `file_changed` |
| `address_wait.hpp` | sleeping at an address of the title's memory |
| `umtx.hpp` | **for the `syscall` instruction**: `umtx_op`, which returns the number of the error. Mutexes in `umtx_mutex.cpp`, the other locks in `umtx_locks.cpp` |
| `functions.hpp`, `exports.cpp` | declarations; the tables and the bridge's services |

Locks are taken in this order: the list of the queues, then that of an object, then a thread's `parking`. A descriptor is never asked with one of them held.

## For a part that sets off events

`services().trigger_event(ident, filter, fflags, data)` works from any thread and reaches every queue that has the event. What a title finds in `data` depends on the filter:

- **Flips and vertical blanks (`kFilterVideoOut`)**: give the argument of the flip shifted left by 16, and nothing below. The queue fills in the low 16 bits: the time (12 bits) and how often
  it has happened since the title last looked (4 bits, no further than 15).
- **The graphics pipe (`kFilterGraphics`)**: `data` arrives as it is given. `sceGnmGetEqEventType` reads the event's number there, so give the number.

Both are taken by whoever gets them, whether `kEventClear` is set or not.

## Functions

`libkernel` and `libkernel_unity` have everything; `libScePosix` and `libkernel_psmkit` the POSIX names.

| functions | state |
|---|---|
| `sceKernelCreateSema`, `DeleteSema`, `WaitSema`, `PollSema`, `SignalSema`, `CancelSema`, `OpenSema`, `CloseSema` | implemented |
| `sceKernelCreateEventFlag`, `Delete`, `Wait`, `Poll`, `Set`, `Clear`, `Cancel`, `Open`, `Close` | implemented |
| `sem_init`, `_destroy`, `_wait`, `_trywait`, `_timedwait`, `_reltimedwait_np`, `_post`, `_getvalue`, `_open`, `_close`, `_unlink`, `_setname`; `scePthreadSemInit`, `Destroy`, `Wait`, `Trywait`, `Timedwait`, `Post`, `Getvalue` | implemented |
| `sceKernelCreateEqueue`, `DeleteEqueue`, `WaitEqueue`, `GetKqueueFromEqueue`; user events with and without edge; timers and fine timers; `sceKernelGetEvent...` | implemented |
| `sceKernelAddReadEvent`, `AddWriteEvent`, `AddFileEvent` and their `Delete` | implemented for files (`files/events.cpp`), sockets and queues. A program without the files part gets `ENOSYS` for what is no such descriptor |
| `kqueue`, `kevent` | implemented for the filters above; processes, signals and asynchronous operations are `EINVAL`, with a line in the log |
| `_umtx_op` | implemented, all 22 operations of FreeBSD 9 |
| the `option` of a semaphore and an event flag | must be null, as in every description of the console: anything else is `EINVAL` |
| the process-shared flag of `sem_init` | accepted: there is one process |
| `sceKernelAddGpuExceptionEvent`, `AddCpumodeEvent` and their `Delete`; `ksem_...`; `__sys_kqueueex`, `__sys_osem_...` | missing: a title that calls one stops with its name |

## Where it is not the console

Known differences:

- Descriptors are asked, every two milliseconds while somebody waits, because a socket of the host does not tell a queue. An event of one says that there is something to read, not how
  much (`data` is 1, or 2048 free bytes for writing; of files it is right). A minimum number of bytes is kept and not looked at, and an event of a descriptor stays for as long as its cause is
  there, with edge or without.
- `sceKernelAddFileEvent` hears of what happens to a file through the title's own functions, not of changes from outside.
- `_umtx_op` does not lend a priority to the owner of a lock, and does not raise it to a mutex's ceiling. The ceiling is kept and told back.
- A `sem_t` that is destroyed while threads wait for it leaves them waiting, and its memory is not used again.
- Names are only those of this process.
- There may be 65535 semaphores and as many event flags; more is `ENOSPC`.

Not known from a console, and decided here:

- Only semaphores and flags made with attribute `0x100` are found by name. What `sceKernelOpenSema` and `CloseSema`, `sem_setname` and `sceKernelGetKqueueFromEqueue` take is taken from
  their twins, because nobody has written it down.
- Of several threads that wait for the same queue, all are woken and the first to look gets the event, as in FreeBSD. The order in which they came does not count.
- A flag for one thread (`0x10`) refuses a second one with `EPERM` only if that one would have to wait.
- Adding a timer that is there already changes its period and its user data, and does not start it again: that is FreeBSD 9's rule.
- A semaphore hands units to a thread that needs few before an earlier one that needs more than there are.

The same as there, and easily taken for a mistake: an event goes when its descriptor is closed, and deleting it then answers `EBADF` and not `ENOENT`; `sceKernelAddFileEvent` does not take the bit
for new links (`0x10`), which `kevent` does.

## Tests

Both call the functions as a title does, by NID through the tables, and repeat everything up to a hundred times in one process, for twenty seconds at most.

`tests/legacy/ps4/system/test_sync.cpp`: rules and errors of semaphores, event flags, POSIX semaphores with and without names, and `_umtx_op`; six threads with different priorities, served one at a
time in the order of the object; units, and what is left of them; what a timeout writes back; cancelling and deleting while three wait; which bits a waiter sees and clears before the next
one is looked at; cancelling a thread in `sem_wait`, which must not swallow the next unit. Then eight threads: four that signal and four that wait, some of which give up all the time; and all
eight on a mutex, a condition variable, a reader-writer lock and a semaphore made of `_umtx_op`, the way libthr makes them.

`tests/legacy/ps4/system/test_equeue.cpp`: rules and errors; events that stay and events that are taken, and their order; timers that nobody looked at in time, fine timers, one that is added
while somebody already waits; deleting a queue, and closing it as a descriptor, while three wait; everything `kevent` can be told about an event, and several changes at once; a made-up socket,
a queue inside a queue, made-up files; flips and ends of the pipe from a thread of the host, how they are counted, and a thread that waits for a hundred of them; four that make and four that take.

With eight threads, all of them are interrupted all the time. A wake-up that is lost makes a test fail or hang.

They cannot say whether the model is right about the console. The rules come from the source of FreeBSD 9 (`kern_event.c`, `kern_umtx.c`, libc's `sem_new.c`), whose kernel the console's descends
from, and for what is the console's own from published research; no console has been asked.

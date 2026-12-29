# system/threads

The threads of a PlayStation 4 title and what they wait on: threads, attributes, keys, cancellation, `pthread_once`, mutexes, condition variables, reader-writer locks, barriers and spin
locks. Every function has two names: `pthread_...`, which returns the number of the error, and `scePthread...`, which returns the same as a kernel error (`0x80020000` + number). The bridge
(`nue_legacy/ps4/bridge/thread.hpp`) starts the host's threads and gives them their stacks and registers; this folder has everything a title sees of them.

| file | what it has |
|---|---|
| `pthread.hpp` | what the other parts of the system layer use: `Pthread`, `self`, `from_handle`, `checkpoint`, `interrupt`, `cancellation_point`, `set_signal_delivery` |
| `wait_queue` | how a thread waits and how another one wakes it: `Waiter`, `WaitQueue`, `park`, `wake`. For everything in the layer that makes threads wait |
| `alarm` | what a parked thread sleeps on: a condition variable, with timed waits that are exact on Windows too |
| `thread_atexit` | the hooks of the title's C library for thread-local objects; `may_unload` for whoever unloads modules |
| `stable.hpp` | the objects behind the title's variables: their memory is never given back, so that a thread which comes too late finds an object and not somebody else's memory |
| `life.hpp`, `pthread.cpp` | which threads exist, and how one is counted, begins and ends |
| `create`, `finish`, `join`, `cancel`, `identity`, `scheduling`, `suspend`, `attributes`, `keys`, `once` | the functions about threads, by subject; declared in `functions.hpp` |
| `mutex`, `mutex_attributes`, `condition`, `rwlock`, `barrier`, `spin` | the functions about locks |
| `deadline` | the title's ways to say how long, as a moment of the host's clock |
| `exports.cpp` | the tables, and what makes a `scePthread...` out of a `pthread_...` |

## For a part that makes threads wait

`wait_queue.hpp` begins with the whole pattern. In short: call `checkpoint` first, wait with `park`, and call `checkpoint` whenever it answers `Interrupted`; the waiter stays in its queue
meanwhile and loses nothing. Functions where POSIX lets a thread be cancelled call `cancellation_point` instead. `checkpoint` may not return: a handler may end the thread, which is a C++
exception, so no lock of the host's may be held there. Costs nothing when nobody has asked anything: one read.

Locks of this folder are taken in this order: that of an object (a mutex's `guard`, a thread's `mutex`), then a thread's `parking`, or the list of the threads. Guest code never runs with
one of them held.

## Functions

`libkernel` and `libkernel_unity` have both names of everything, `libScePosix` and `libkernel_psmkit` the POSIX ones.

| functions | state |
|---|---|
| `pthread_create`, `_create_name_np`, `_join`, `_timedjoin_np`, `_detach`, `_exit`, `_self`, `_equal`, `_yield`, `_getthreadid_np`, `_main_np`, `_getname_np`, `_rename_np`, `_getcpuclockid`; `sched_yield` | implemented |
| `pthread_cancel`, `_setcancelstate`, `_setcanceltype`, `_testcancel`, `_cleanup_push`, `_cleanup_pop` and their `__..._imp` | implemented |
| `pthread_getprio`, `_setprio`, `_getschedparam`, `_setschedparam`, `_getaffinity_np`, `_setaffinity_np`; `sched_get_priority_min`, `_max` | implemented; see below for what the host makes of them |
| `pthread_suspend_np`, `_resume_np`, `_suspend_all_np`, `_resume_all_np`, `_single_np`, `_multi_np` | implemented; see below for the moment |
| `pthread_attr_*`: `init`, `destroy`, `get_np`, stack, guard, detach state, scheduling, scope, affinity, `setcreatesuspend_np`; `pthread_set_defaultstacksize_np` | implemented |
| `pthread_key_create`, `_key_delete`, `_getspecific`, `_setspecific`; `pthread_once` | implemented |
| `pthread_mutex_*`: `init`, `destroy`, `lock`, `trylock`, `timedlock`, `reltimedlock_np`, `unlock`, `isowned_np`, spin and yield loops, name; `pthread_mutexattr_*` | implemented |
| `pthread_cond_*`: `init`, `destroy`, `wait`, `timedwait`, `reltimedwait_np`, `signal`, `signalto_np`, `broadcast`, name; `pthread_condattr_*` | implemented |
| `pthread_rwlock_*`: `init`, `destroy`, `rdlock`, `wrlock`, their `try`, `timed` and `reltimed`, `unlock`, name; `pthread_rwlockattr_*` | implemented |
| `pthread_barrier_*`, `pthread_barrierattr_*`, `pthread_spin_*` | implemented |
| `_sceKernelSetThreadDtors`, `SetThreadAtexitCount`, `SetThreadAtexitReport`, `RtldThreadAtexitIncrement`, `RtldThreadAtexitDecrement` | implemented; nothing calls `may_unload` yet |
| priority protocol and ceiling of a mutex, type of a reader-writer lock, `solosched`, concurrency, `scePthreadSetBesteffort` | accepted: the arguments are checked, kept and told back |
| `pthread_atfork` | accepted: nothing forks |
| `pthread_get_user_context_np`, `_set_user_context_np`, `_suspend_user_context_np`, `_resume_user_context_np`, `_get_specificarray_np`, `_getstack_np`, `_setschedparam_np`, `_switch_add_np`, `_switch_delete_np`; `sched_getparam`, `_setparam`, `_getscheduler`, `_setscheduler`, `_rr_get_interval`; `scePthreadRegisterThreadDeathHook`, `sceKernelGetThreadName` | missing: a title that calls one stops with its name |

A few of the `sce` twins differ in more than the error: `scePthreadCreate` takes a name, and so do those that make locks; `scePthreadMutexTimedlock`, `CondTimedwait`, `RwlockTimedrdlock`
and `RwlockTimedwrlock` take microseconds from now, where the POSIX ones take a moment; `scePthreadGetaffinity` and `Setaffinity` take the mask itself.

## Where it is not the console

What one thread asks of another:

- A thread is never stopped in the middle of its own code, because it could hold a lock of the host. A suspension, an exception of another thread and a cancellation of the asynchronous
  kind take effect at its next call of the system, or at once where it waits. One that calculates for long without calling anything is not reached.
- `pthread_suspend_np` waits up to 20 ms for the other thread to stand still, and returns then in any case.
- A program that has not called `set_signal_delivery` writes a line in the log for every exception raised for a thread, and goes on.

The end of a thread:

- `pthread_exit` and cancellation run the cleanup handlers, the destructors of thread-local objects and those of the keys, in this order. Destructors of C++ objects in the title's frames
  do not run.
- Calling `pthread_exit` from one of those last functions stops the title with a message.
- Threads of the host that have called in get an identity of their own, which nobody can join. Destructors of their keys do not run when they end.

Scheduling:

- The console's 512 priorities become four of the host's, and none of them is above "high". The numbers themselves are kept and told back. Waiters are woken in the order they came, whatever
  their priority.
- The cores a title chooses are kept and told back, and only given to the host with `SystemConfig::forward_affinity`. A mask without any of the console's cores is an error; for a new thread
  it means those of its creator.
- A priority outside of 256 to 767 is `EINVAL` for a living thread. That is what the source of FreeBSD suggests; it is not known from a console.

Waiting:

- The time of day is only right to a millisecond here, so waits until such a moment take up to a millisecond more. Other waits are never too short, and as late as
  the host's timers make them; how much that is has not been measured beyond what the test asks. Before Windows 10 1803 it is a tick of the system's clock, up to 15.6 ms.
- A mutex tries for a moment before its thread sleeps, also those whose type does not say so.
- A lock that is destroyed while threads wait for it leaves them waiting, and its memory is not used again. On the console it is.

Small things: threads without a name are called `Thread1`, `Thread2` ...; a stack has 16 KiB at least; `scePthreadCondSignalto` for a thread that does not wait there is `0x80020001`.

## Tests

Both call the functions as a title does, by NID through the tables, and run everything a hundred times in one process.

`tests/legacy/ps4/system/test_pthread.cpp`: results and errors of joining, with two threads that want the same one; detaching before and after the end; stacks of the system and of the title;
the attributes; the order of a thread's end; keys that are deleted and made again while a thread holds a value; cancellation in a wait, before one, forbidden, while joining and
asynchronous; a thread that ends with a lock, and one that ends inside `pthread_once` while others wait; priorities, cores and names; suspension; a handler run three times in threads that
wait for a mutex, a condition, both sides of a reader-writer lock, a barrier and a thread, while the handler itself has to wait; threads of the host. Once, at the end, a whole title whose
main thread leaves with `pthread_exit` and is joined by its worker.

`tests/legacy/ps4/system/test_pthread_sync.cpp`: the rules and errors of every lock with one thread at a time; eight threads on mutexes of every type, on reader-writer locks,
barriers and spin locks; eight that use the same static initialisers first at the same moment; four that make and four that take; the order of wake-ups; timeouts by both clocks;
waits of a millisecond, which must not take a tick of Windows' clock. In the runs with eight, some give up after next to no time and all are interrupted all the time, and none that
waits for ever may be forgotten. It prints how long those waits took and what an uncontended lock and unlock cost (`ctest -V` shows it).

They cannot say whether the model is right about the console. The rules come from the source of FreeBSD 9 (libthr), whose library the console's descends from, and from published research; no
console has been asked.

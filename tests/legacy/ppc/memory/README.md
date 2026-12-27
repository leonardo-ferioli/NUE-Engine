# Loads and stores as recompiled code

`list.hpp` has the instructions, `reference.hpp` the model they are compared with, `run.cpp` the comparison, for memory and (`slow.toml`) for the bridge's hooks. `marked*` is a guest
that the test recompiles itself, to say which stores go to the write-gather pipe and which immediates are relocated. What is translated, and what differs from the
consoles: [integer/README.md](../integer/README.md).

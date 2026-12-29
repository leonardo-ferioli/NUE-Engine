The headers of a C library that libunwind asks for, as small as it needs them. The functions behind them are host functions of the test (`imports.cpp`, `process.cpp`). They
are for guests alone: files compiled for this machine never see this folder.

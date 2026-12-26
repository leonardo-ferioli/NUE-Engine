# ps4/net: sockets, connection, HTTP, the online services

| Folder | Library | State |
|---|---|---|
| `address/` | - | addresses in the title's layout, and how far each is: written, tested |
| `host/` | - | the sockets of the machine: missing |
| `socket/` | libSceNet, the POSIX functions of libkernel | missing |
| `control/` | libSceNetCtl | missing |
| `http/` | libSceHttp, libSceHttp2, libSceSsl | missing |
| `online/` | libSceNp* | missing. The answer will be a console that is signed in locally and offline |

How far the sockets go is the host program's decision (`Reach`): only this machine by default.

## Tests

`address`. Tests that open sockets use the loopback address.

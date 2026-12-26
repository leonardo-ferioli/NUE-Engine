# ps4/input: the DualShock 4

| Folder | Library | State |
|---|---|---|
| `pad/` | libScePad | a controller of the machine in the title's layout: written, tested. The functions: missing |
| `desktop/` | libSceMouse, libSceKeyboard | missing |

Buttons go by place: the lower one is the cross, whatever is printed on it. The click of the touch pad is the "back" button. There is no touch, no motion and no light bar unless the
machine's controller has them and the host program says so (`InputConfig`): the title reads a pad that lies still, and its colour is accepted.

## Tests

`convert`.

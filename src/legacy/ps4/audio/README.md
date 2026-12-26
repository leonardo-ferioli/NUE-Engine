# ps4/audio: ports, codec jobs, synthesiser

| Folder | Library | State |
|---|---|---|
| `out/` | libSceAudioOut, libSceAudioIn | the formats of a port: written, tested. The ports: declared only (`port.hpp`) |
| `codecs/` | - | one interface for ATRAC9, MP3 and AAC (`codec.hpp`); no decoder yet |
| `ajm/` | libSceAjm | missing |
| `ngs2/` | libSceNgs2 | missing |
| `audio3d/` | libSceAudio3d | missing |

The sound ends in a `nue_mixer`: the program's (`AudioConfig::mixer`) or one the module makes. Without a device grains are still taken at their pace, because that pace is the title's clock.

## Tests

`format`: port formats, and the layer without a device.

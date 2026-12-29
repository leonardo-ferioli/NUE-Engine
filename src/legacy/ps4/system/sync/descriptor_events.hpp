// What descriptors have to say to event queues: that there is something to read, or room to write. Sockets and queues answer by themselves (Descriptor::poll of
// the bridge's services). For files the files part gives a function here; until it does, sceKernelAddReadEvent and its like answer ENOSYS for whatever is no
// such descriptor.
#pragma once
#include <cstdint>

namespace nue::legacy::ps4::system::sync {

// What happens to a file, as sceKernelAddFileEvent asks for it: NOTE_DELETE ... of FreeBSD.
enum FileNote : uint32_t { kNoteDelete = 1, kNoteWrite = 2, kNoteExtend = 4, kNoteAttributes = 8, kNoteLink = 0x10, kNoteRename = 0x20, kNoteRevoke = 0x40 };

struct FileEvents {
    // How many bytes there are between where the file stands and its end; it can always be written to. 0, or kEBADF: nobody has that number.
    int32_t (*bytes_left)(int32_t number, uint64_t& bytes);
};
void set_file_events(const FileEvents& events);                             // before the title starts
void file_changed(int32_t number, uint32_t notes);                          // any thread: something of FileNote has happened to an open file

// ---- the queues' side
struct Look {
    int32_t error = 0;                                                      // kEBADF: nobody has the number; kENOSYS: nobody here knows what it is
    const void* object = nullptr;                                           // what the number stands for, if it is no file
    bool ready = false, ended = false;                                      // ended: the other side has closed it
    uint64_t bytes = 0;                                                     // at least
};
Look look_at(int32_t number, bool to_write);

}  // namespace nue::legacy::ps4::system::sync

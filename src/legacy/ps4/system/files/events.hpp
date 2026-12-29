// What event queues hear of files: sceKernelAddReadEvent, AddWriteEvent and AddFileEvent over a descriptor of a file (sync/descriptor_events.hpp).
#pragma once
#include "sync/descriptor_events.hpp"

#include <cstdint>
#include <string>

namespace nue::legacy::ps4::system::files {

using sync::kNoteAttributes, sync::kNoteDelete, sync::kNoteExtend, sync::kNoteLink, sync::kNoteRename, sync::kNoteWrite;

void connect_events();
bool watched();                                                          // a queue has asked about a file. Until then the two below do nothing
void changed(const std::string& guest, uint32_t notes);                  // to every number that this file is open with. Hold no lock
void changed_in_folder(const std::string& guest, uint32_t notes);        // the same for the folder it lies in

}  // namespace nue::legacy::ps4::system::files

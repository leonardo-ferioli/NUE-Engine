// Files by their names: what ob/ and the files of this folder need of each other.
#pragma once
#include "io/volume.hpp"

namespace nue::legacy::xbox::system::io {

// IoCreateFile's arguments, as the caller wrote them.
struct Wish { uint32_t access = 0, attributes = 0, share = 0, disposition = kOpen, options = 0, flags = 0; int64_t allocation = 0; };
// The file object, with the caller's reference and no handle yet. `information`: what the status block will say.
NtStatus open_file(Kernel& k, const ObjectAttributes& attributes, const Wish& wish, uint32_t& file, uint32_t& information);
// Which volume and which path in it. The path may end in '\'.
NtStatus find_place(Kernel& k, const ObjectAttributes& attributes, Volume*& v, std::string& path);
NtStatus directory_there(Kernel& k, uint32_t device, const std::string& path);              // for the target of a symbolic link

// FileObject::Access and SHARE_ACCESS
uint8_t access_bits(uint32_t access, uint32_t share);
NtStatus check_share(FileObject& f, uint32_t access, uint32_t share, ShareAccess& s, bool update);
void drop_share(const FileObject& f, ShareAccess& s);

struct Control { uint32_t code, in, in_bytes, out, out_bytes; };
NtStatus device_control(Kernel& k, Volume& v, const Control& c, uint32_t& information);     // of NtDeviceIoControlFile, and of a request to the device

int64_t now(Kernel& k);                                             // the date that a file gets which is written at this moment
uint32_t shown_attributes(const Node& node);

void add_creation(Exports& e);          // NtCreateFile, NtOpenFile, IoCreateFile, NtDeleteFile
void add_cleanup(Kernel& k);            // the end of a file object
void add_sharing(Exports& e);
void add_read_write(Exports& e);
void add_scatter(Exports& e);
void add_information(Exports& e);
void add_set_information(Exports& e);
void add_listing(Exports& e);
void add_volume_information(Exports& e);
void add_control(Exports& e);
void add_cache(Exports& e);

}  // namespace nue::legacy::xbox::system::io

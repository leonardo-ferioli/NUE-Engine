// The end of a file object, in two steps as on the console. With its last handle the file is over for the others: its share of the access goes, and a file that was to be deleted is.
// The object itself goes when nobody holds a pointer to it any more.
#include "io/devices.hpp"
#include "io/files.hpp"
#include "io/marks.hpp"
#include "io/requests.hpp"

namespace nue::legacy::xbox::system::io {
namespace {
void last_handle(Kernel& k, uint32_t file) {
    OpenFile* const open = k.objects.host<OpenFile>(file);
    if (!open || open->closed) return;
    open->closed = true;
    FileObject& f = *k.ptr<FileObject>(file);
    f.Flags |= kCleanedUp;
    Node& node = *open->node;
    Volume& v = *node.volume;
    if (v.kind != Volume::Kind::Disc) drop_share(f, node.share);
    --node.opens;
    if (open->dismounts != v.dismounts) return;                     // there is no such file any more
    if (open->delete_on_close) node.delete_pending = true;
    if (node.path.empty()) {
        if (v.formatted && !node.opens) dismount(k, v);             // a program that formats and does not say that it is done
        return;
    }
    if (node.delete_pending && !node.share.OpenCount && !node.deleted) {
        if (node.directory && !empty_directory(node)) node.delete_pending = false;          // something came in since it was marked
        else if (remove(k, node) != kStatusSuccess) node.delete_pending = false;
        return;
    }
    if (node.opens || node.deleted) return;
    settle(k, node);                                                // so that the host has all of it, with its date
    if (node.file) nue_file_close(node.file);
    node.file = 0;
    if (node.dated) keep_mark(node);
}
void last_reference(Kernel& k, uint32_t file) {
    last_handle(k, file);                                           // nothing to do, unless it never had a handle
    const FileObject& f = *k.ptr<FileObject>(file);
    if (f.CompletionContext) {
        k.objects.dereference(k.ptr<CompletionContext>(f.CompletionContext)->Port);
        k.free(f.CompletionContext);
    }
    if (f.DeviceObject && k.objects.host<OpenFile>(file)) device_closed(k, f.DeviceObject);
}
}  // namespace

void add_cleanup(Kernel& k) {
    k.objects.on_close(ObjectType::File, [&k](uint32_t file) { last_handle(k, file); });
    k.objects.on_delete(ObjectType::File, [&k](uint32_t file) { last_reference(k, file); });
}

}  // namespace nue::legacy::xbox::system::io

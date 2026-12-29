// make_title <linked by ld.lld with ps4.ld> <module.prx> <name>: the same program as the console has it. PlayStation 4's files have dynamic tables of their
// own, with hashes for names, and no linker outside the SDK writes them; the image writer of the loader's tests does. It gets the three segments as the
// linker filled them, and every relocation, import and export of the ordinary tables one by one. What cannot be carried over ends with an error.
#include "ps4/support/image_writer.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

using namespace nue::ps4test;
namespace {

constexpr uint64_t kCodeRoom = 0x60000, kRelroRoom = 0x20000, kDataRoom = 0x10000, kDone = 0x1000000;      // ps4.ld
constexpr uint32_t kSymbols = 11, kNoBits = 8, kRelocations = 4;                                           // kinds of sections
constexpr uint32_t kGnuEhFrame = 0x6474E550;

struct Section { uint32_t name, type; uint64_t flags, address, offset, size; uint32_t link, info; uint64_t alignment, entry_size; };
struct Symbol { uint32_t name; uint8_t info, other; uint16_t section; uint64_t value, size; };
struct Relocation { uint64_t offset; uint32_t type, symbol; int64_t addend; };

[[noreturn]] void stop(const std::string& what) { std::fprintf(stderr, "make_title: %s\n", what.c_str()); std::exit(1); }
std::string text(const Bytes& f, uint64_t at) {
    const auto end = std::find(f.begin() + std::ptrdiff_t(std::min<uint64_t>(at, f.size())), f.end(), uint8_t(0));
    if (end == f.end()) stop("a name is outside the file");
    return std::string(f.begin() + std::ptrdiff_t(at), end);
}

Bytes title_of(const Bytes& f, const std::string& name) {
    if (f.size() < 0x40 || get<uint32_t>(f, 0) != 0x464C457F || get<uint16_t>(f, 0x12) != 62) stop("not an ELF for x86-64");
    const uint64_t table = get<uint64_t>(f, 0x28);
    const uint16_t count = get<uint16_t>(f, 0x3C);
    if (table > f.size() || count * sizeof(Section) > f.size() - table) stop("the sections are outside the file");
    std::vector<Section> sections;
    for (uint16_t i = 0; i < count; ++i) sections.push_back(get<Section>(f, table + i * sizeof(Section)));
    const Section& names = sections.at(get<uint16_t>(f, 0x3E));

    // the segments: what the linker put into the room of each
    Bytes code, relro, data;
    uint64_t zeros = 0, header = 0, header_bytes = 0;
    const Section* symbols = nullptr;
    for (const Section& s : sections) {
        if (s.type == kSymbols) symbols = &s;
        if (!(s.flags & 2) || s.address >= kDone || s.size == 0) continue;                                 // not loaded, or of no use to the console
        const uint64_t end = s.address + s.size, data_at = kCodeRoom + kRelroRoom;
        if (s.type == kNoBits) {
            if (s.address < data_at) stop("zeros in a segment that has none");
            zeros = std::max(zeros, end > data_at + kDataRoom ? end - data_at - kDataRoom : 0);
            continue;
        }
        if (s.offset > f.size() || s.size > f.size() - s.offset) stop("a section is outside the file");
        struct Room { Bytes& bytes; uint64_t from, size; };
        const Room room = s.address < kCodeRoom ? Room{code, 0, kCodeRoom}
                        : s.address < data_at   ? Room{relro, kCodeRoom, kRelroRoom} : Room{data, data_at, kDataRoom};
        Bytes& into = room.bytes;
        const uint64_t from = room.from;
        if (end - from > room.size) stop("section " + text(f, names.offset + s.name) + " goes beyond its segment");
        if (into.size() < end - from) into.resize(end - from);
        std::copy_n(f.begin() + std::ptrdiff_t(s.offset), s.size, into.begin() + std::ptrdiff_t(s.address - from));
        if (text(f, names.offset + s.name) == ".eh_frame_hdr") { header = s.address; header_bytes = s.size; }
    }
    if (code.empty() || !symbols || !header) stop("no code, no symbols or no unwind data");
    WriterOptions options;
    options.code_room = kCodeRoom;
    options.relro_room = kRelroRoom;
    options.data_room = kDataRoom;
    ImageWriter w(ImageKind::SharedObject, name, options);
    if (w.constant_bytes(code) != 0 || (!relro.empty() && w.relro_bytes(relro) != kCodeRoom) || (!data.empty() && w.data_bytes(data) != kCodeRoom + kRelroRoom))
        stop("a segment is not where it was linked for");
    if (zeros) w.zeros(zeros, 1);

    // imports by the hash of their names, exports, relocations
    std::vector<uint32_t> numbers(symbols->size / sizeof(Symbol));                                         // of the imports, in the new table
    const Section& strings = sections.at(symbols->link);
    for (size_t i = 1; i < numbers.size(); ++i) {
        const Symbol s = get<Symbol>(f, symbols->offset + i * sizeof(Symbol));
        const std::string symbol = text(f, strings.offset + s.name);
        if (s.section == 0) numbers[i] = w.import_symbol("libhost", "libhost", symbol);
        else if (s.value < kDone) w.export_symbol(symbol, s.value, (s.info & 15) == 2 ? SymbolKind::Function : SymbolKind::Data, s.size);
    }
    for (const Section& s : sections) {
        if (s.type != kRelocations || !(s.flags & 2)) continue;
        for (uint64_t at = 0; at < s.size; at += sizeof(Relocation)) {
            const Relocation r = get<Relocation>(f, s.offset + at);
            const Symbol target = get<Symbol>(f, symbols->offset + r.symbol * sizeof(Symbol));
            const uint32_t import = numbers.at(r.symbol);
            const bool own = r.symbol == 0 || target.section != 0;
            switch (Rel(r.type)) {
            case Rel::Relative: w.relocation(Rel::Relative, r.offset, 0, r.addend); break;
            case Rel::Address64: case Rel::GlobalData: case Rel::JumpSlot:
                if (own) w.pointer(r.offset, target.value + uint64_t(r.addend));
                else w.relocation(Rel(r.type), r.offset, import, r.addend);
                break;
            default: stop("a relocation of type " + std::to_string(r.type));
            }
        }
    }
    WrittenImage made = w.finish();

    // The unwind data is the linker's. The writer names only its own, so its program header is added here; there is room, the first segment starts on a page.
    Bytes& out = made.file;
    const uint16_t headers = get<uint16_t>(out, 0x38);
    const uint64_t at = 0x40 + headers * 0x38ull;
    if (at + 0x38 > made.code.file) stop("no room for one more program header");
    put(out, at, kGnuEhFrame);
    put(out, at + 4, uint32_t(4));
    const uint64_t rest[6] = {made.code.file + header, header, header, header_bytes, header_bytes, 4};
    std::memcpy(out.data() + at + 8, rest, sizeof rest);
    put(out, 0x38, uint16_t(headers + 1));
    return std::move(out);
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) stop("make_title <linked.elf> <module.prx> <name>");
    std::ifstream in(argv[1], std::ios::binary);
    const Bytes linked{std::istreambuf_iterator<char>(in), {}};
    const Bytes title = title_of(linked, argv[3]);
    std::ofstream out(argv[2], std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(title.data()), std::streamsize(title.size()));
    out.close();
    if (!out) stop(std::string("cannot write ") + argv[2]);
    return 0;
}

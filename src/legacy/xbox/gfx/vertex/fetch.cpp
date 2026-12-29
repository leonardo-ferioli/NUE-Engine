// The vertices of a batch, as the shaders take them: from the game's arrays, by ranges or by indices; from the stream, in the layout of the arrays; or given by hand.
#include "interface.hpp"
#include "vertex/formats.hpp"
#include "vertex/primitives.hpp"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <string>

namespace nue::legacy::xbox::gfx {
namespace {

using vtx::ElementFormat;

constexpr uint32_t kAttributes = 16;

// The things that can be wrong with a game's arrays, each said once: they would be wrong again sixty times a second.
enum Complaint : uint32_t { kOutside, kUnknownType };
void say_once(DeviceHost& host, Complaint what, const std::string& text) {
    static std::atomic<uint32_t> said{0};
    if (!(said.fetch_or(1u << what) & 1u << what)) host.log(text);
}

struct Array {
    uint32_t attribute = 0;
    ElementFormat format;
    uint32_t address = 0;                                           // physical, of vertex 0
};
struct Arrays {
    std::array<Array, kAttributes> array;
    uint32_t count = 0;
};

Arrays enabled_arrays(const KelvinState& state, DeviceHost& host) {
    Arrays all;
    for (uint32_t n = 0; n < kAttributes; ++n) {
        const ElementFormat format = vtx::element_format(state.get(kVertexArrayFormat + 4 * n));
        if (!format.known) say_once(host, kUnknownType, "xbox_gfx: vertex attribute " + std::to_string(n) + " has the element type " + std::to_string(uint32_t(format.type)) + ", which is none: it is left out");
        if (!format.components) continue;
        const uint32_t offset = state.get(kVertexArrayOffset + 4 * n);
        const KelvinState::Dma& memory = offset >> 31 ? state.vertex_b : state.vertex_a;
        all.array[all.count++] = {n, format, memory.base + (offset & 0x7FFFFFFF)};
    }
    return all;
}

using Runs = std::vector<Batch::Range>;                             // numbers of vertices in the arrays, one after the other

// Only the vertices that the indices name are converted, each once, in the order of the arrays. `renumbered`: the same indices into what is converted.
void runs_of_indices(const std::vector<uint32_t>& indices, Runs& runs, std::vector<uint32_t>& renumbered) {
    const auto [lowest, highest] = std::minmax_element(indices.begin(), indices.end());
    const uint32_t low = *lowest;
    const uint64_t span = uint64_t(*highest) - low + 1;
    renumbered.resize(indices.size());
    const auto name = [&](uint32_t vertex) {
        if (!runs.empty() && runs.back().first + runs.back().count == vertex) ++runs.back().count;
        else runs.push_back({vertex, 1});
    };
    if (span <= 4 * uint64_t(indices.size()) + 4096) {              // a table over all of them
        std::vector<uint32_t> place(size_t(span), 0);
        for (const uint32_t i : indices) place[i - low] = 1;
        uint32_t next = 0;
        for (uint32_t n = 0; n < span; ++n) if (place[n]) { place[n] = next++; name(low + n); }
        for (size_t n = 0; n < indices.size(); ++n) renumbered[n] = place[indices[n] - low];
    } else {                                                        // a few vertices far apart
        std::vector<uint32_t> sorted = indices;
        std::sort(sorted.begin(), sorted.end());
        sorted.erase(std::unique(sorted.begin(), sorted.end()), sorted.end());
        for (const uint32_t vertex : sorted) name(vertex);
        for (size_t n = 0; n < indices.size(); ++n) renumbered[n] = uint32_t(std::lower_bound(sorted.begin(), sorted.end(), indices[n]) - sorted.begin());
    }
}

// Pages of one allocation of the game may lie apart in the host: then the piece is put together first.
bool convert_run(PhysicalMemory& ram, const Array& a, Batch::Range run, float* to, uint32_t step, std::vector<uint8_t>& together) {
    const uint64_t offset = uint64_t(run.first) * a.format.stride, bytes = uint64_t(run.count - 1) * a.format.stride + a.format.bytes;
    if (offset + bytes > ram.size()) return false;
    const uint32_t address = uint32_t(a.address + offset);
    const uint8_t* from = ram.at(address, uint32_t(bytes));
    if (!from) {
        together.resize(size_t(bytes));
        if (!ram.read(address, together.data(), uint32_t(bytes))) return false;
        from = together.data();
    }
    vtx::convert_elements(a.format, from, a.format.stride, run.count, to, step);
    return true;
}

bool from_arrays(const KelvinState& state, const Batch& batch, DeviceHost& host, Vertices& out) {
    const Arrays arrays = enabled_arrays(state, host);
    if (!arrays.count) return false;
    Runs runs;
    if (batch.indices.empty()) { for (const Batch::Range& r : batch.ranges) if (r.count) runs.push_back(r); }
    else runs_of_indices(batch.indices, runs, out.indices);
    uint64_t count = 0;
    for (const Batch::Range& r : runs) count += r.count;
    if (!count || count > 0xFFFFFFFFu) return false;

    out.count = uint32_t(count);
    out.values.resize(size_t(count) * arrays.count);
    std::vector<uint8_t> together;
    for (uint32_t n = 0; n < arrays.count; ++n) {
        const Array& a = arrays.array[n];
        out.attributes |= 1u << a.attribute;
        float* to = out.values[n].data();
        for (const Batch::Range& run : runs) {
            if (!convert_run(host.ram(), a, run, to, 4 * arrays.count, together)) {
                say_once(host, kOutside, "xbox_gfx: the array of vertex attribute " + std::to_string(a.attribute) + " lies outside RAM (address " + std::to_string(a.address) + ", stride "
                    + std::to_string(a.format.stride) + ", vertices from " + std::to_string(run.first) + "): the draw is left out");
                return false;
            }
            to += size_t(run.count) * 4 * arrays.count;
        }
    }
    return true;
}

// In the stream every attribute begins at a word of its own, and so does every vertex. A last vertex that is not whole is none.
bool from_stream(const KelvinState& state, const Batch& batch, DeviceHost& host, Vertices& out) {
    const Arrays arrays = enabled_arrays(state, host);
    uint32_t bytes = 0;
    std::array<uint32_t, kAttributes> at{};
    for (uint32_t n = 0; n < arrays.count; ++n) { at[n] = bytes; bytes += (arrays.array[n].format.bytes + 3u) & ~3u; }
    if (!bytes) return false;
    out.count = uint32_t(batch.inline_words.size() * 4 / bytes);
    if (!out.count) return false;
    out.values.resize(size_t(out.count) * arrays.count);
    const uint8_t* from = reinterpret_cast<const uint8_t*>(batch.inline_words.data());
    for (uint32_t n = 0; n < arrays.count; ++n) {
        out.attributes |= 1u << arrays.array[n].attribute;
        vtx::convert_elements(arrays.array[n].format, from + at[n], bytes, out.count, out.values[n].data(), 4 * arrays.count);
    }
    return true;
}

// Each vertex has all sixteen attributes. Most never change within a batch, and the present value, which is that of the last vertex, is among the constants.
bool by_hand(const KelvinState& state, const Batch& batch, Vertices& out) {
    out.attributes = 1;
    std::array<uint32_t, kAttributes> column{};
    uint32_t columns = 1;
    for (uint32_t n = 1; n < kAttributes; ++n) {
        const bool changes = std::any_of(batch.vertices.begin(), batch.vertices.end(), [&](const auto& v) { return std::memcmp(&v[n], &state.attribute[n], sizeof v[n]) != 0; });
        if (changes) { out.attributes |= 1u << n; column[columns++] = n; }
    }
    out.count = uint32_t(batch.vertices.size());
    out.values.resize(size_t(out.count) * columns);
    size_t to = 0;
    for (const auto& v : batch.vertices) for (uint32_t n = 0; n < columns; ++n) out.values[to++] = v[column[n]];
    return true;
}

}  // namespace

bool fetch_vertices(const KelvinState& state, const Batch& batch, DeviceHost& host, Vertices& out) {
    out.attributes = out.count = 0;                                 // the lists keep their storage from draw to draw
    out.indices.clear();
    const bool some = !batch.vertices.empty() ? by_hand(state, batch, out) : !batch.inline_words.empty() ? from_stream(state, batch, host, out) : from_arrays(state, batch, host, out);
    const uint32_t named = out.indices.empty() ? out.count : uint32_t(out.indices.size());
    if (some && vtx::assemble(batch.primitive, vtx::shading_of(state), named, out.indices, out.topology)) return true;
    out.attributes = out.count = 0;
    out.values.clear();
    out.indices.clear();
    return false;
}

}  // namespace nue::legacy::xbox::gfx

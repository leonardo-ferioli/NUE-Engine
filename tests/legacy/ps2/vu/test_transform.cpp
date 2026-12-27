// What vector unit 1 is there for: a list of vertices goes through a matrix, is clipped against the picture, divided by w, turned into the whole numbers of the graphics chip and put in a packet, which XGKICK sends, while
// the VIF has the next list ready in the other half of the memory (XTOP). The program is NUE's own, written the way games write them: it is started once (MSCAL) and goes on for every list after that (MSCNT).
//
// What must come out is calculated here with the host's floating point, and the numbers are chosen so that no operation has anything to cut off: products of few bits, and every w is a power of two. The cycles were
// counted by hand, beside the program.
#include "unit_support.hpp"

#include <cmath>

using namespace vu_test;

namespace {

struct Vertex { float x, y, z; uint32_t color; };

// A list in the unit's memory, from the quadword on that XTOP gives:
//   0        how many vertices (x)
//   1        the tag of the packet: two registers for each vertex, RGBAQ and XYZ2
//   2 ..     two quadwords for a vertex: position with w = 1, colour as four whole numbers
// The packet is made 0x80 quadwords after the list. From 0x380 on: the matrix in four columns, then scale and offset of the picture.
struct Transform {
    Program program;
    uint32_t go_on = 0;                                          // where MSCNT goes on, in bytes from the start

    Transform() {
        Program& p = program;
        for (uint32_t n = 0; n < 6; ++n) p(LQ(xyzw, 1 + n, 0x380 + int(n), 0));                    // vf1 to vf4 the columns, vf5 scale, vf6 offset
        const int list = p.here();                               // eight pairs that wait for nobody
        p(XTOP(2));
        p(ILW(x, 4, 0, 2));                                      // vi4: vertices left
        p(LQ(xyzw, 7, 1, 2));
        p(IADDIU(5, 2, 2));                                      // vi5: the next one
        p(IADDIU(6, 2, 0x80));                                   // vi6: where the packet is written
        p(IADDIU(7, 6, 0));                                      // vi7: where it begins
        p(FCSET(0));
        p(SQI(xyzw, 7, 6));
        const int vertex = p.here();                             //  cycle
        p(LQI(xyzw, 10, 5));                                     //  0    position
        p(LQI(xyzw, 11, 5));                                     //  1    colour
        p(MULAbc(xyzw, 1, 10, lane_x), ISUBIU(4, 4, 1));         //  4    waits for vf10
        p(MADDAbc(xyzw, 2, 10, lane_y));                         //  5
        p(MADDAbc(xyzw, 3, 10, lane_z));                         //  6
        p(MADDbc(xyzw, 12, 4, 10, lane_w));                      //  7
        p(SQI(xyzw, 11, 6));                                     //  8
        p(CLIP(12, 12), DIV(0, lane_w, 12, lane_w));             // 11    waits for vf12
        p.nops(3);                                               // 12
        p(FCAND(0x3FFFF));                                       // 15    is this vertex outside, or one of the two before it?
        p(IADDIU(8, 1, 0x7FFF));                                 // 16    0x8000 if so: bit 15 beside a position tells the chip not to draw the triangle that ends there
        p(WAITQ);                                                // 18
        p(MULq(xyz, 12, 12));                                    // 19
        p(MFIR(w, 13, 8));                                       // 20
        p(MULAbc(xyzw, 6, 0, lane_w));                           // 21
        p(MADD(xyz, 12, 12, 5));                                 // 23    waits for vf12
        p(FTOI4(xy, 13, 12));                                    // 27    and again. The chip has four bits behind the point
        p(FTOI0(z, 13, 12));                                     // 28
        p(IBNE(4, 0, vertex));                                   // 29
        p(SQI(xyzw, 13, 6));                                     // 32    waits for vf13z
        p(XGKICK(7));
        p.end();
        go_on = p.bytes();
        p(B(list));
        p(NOP);
    }
};

struct Packet { uint32_t quadword; std::vector<Vec4> quads; };

Vec4 color_of(const Vertex& v) { return bits(v.color & 0xFF, v.color >> 8 & 0xFF, v.color >> 16 & 0xFF, v.color >> 24); }

}  // namespace

TEST_CASE(lists_of_vertices_become_packets) {
    Unit u;
    Transform transform;
    constexpr uint32_t kStart = 0x100;
    u.load(transform.program, kStart);
    std::vector<Packet> packets;
    u.vu.kick = [&](uint32_t quadword) {
        Packet p = {quadword, {}};
        const uint32_t vertices = u.quad(quadword).u32[0] & 0x7FFF;
        for (uint32_t n = 0; n <= 2 * vertices; ++n) p.quads.push_back(u.quad(quadword + n));
        packets.push_back(p);
    };
    // Twice as large, w = z + 1; a picture of 640 by 224 in the middle of the chip's plane
    const float matrix[4][4] = {{2, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, 1, 0}, {0, 0, 1, 1}}, scale[3] = {320, -112, 8}, offset[3] = {2048, 2048, 16};
    for (uint32_t column = 0; column < 4; ++column) u.set_quad(0x380 + column, floats(matrix[0][column], matrix[1][column], matrix[2][column], matrix[3][column]));
    u.set_quad(0x384, floats(scale[0], scale[1], scale[2], 0));
    u.set_quad(0x385, floats(offset[0], offset[1], offset[2], 0));

    const std::vector<Vertex> lists[2] = {
        {{0, 0, 1, 0x80402010}, {0.5f, -0.25f, 0, 0x11223344}, {-0.5f, 0.75f, 3, 0x55667788}, {0.25f, 0.25f, 7, 0x99AABBCC}, {4, 0, 1, 0xDDEEFF00}, {0, 0, 0, 0x01020304}, {0, 0.5f, 1, 0x05060708}, {0.125f, 0.5f, 3, 0x7F7F7F7F}},
        {{0, -4, 1, 0x01010101}, {0.5f, 0.5f, 0, 0x02020202}, {-0.5f, -0.5f, 0, 0x03030303}, {-0.5f, 0.5f, 1, 0x04040404}},
    };
    const uint32_t tops[2] = {0x000, 0x1C0};
    unsigned hidden = 0;
    for (unsigned round = 0; round < 4; ++round) {
        const std::vector<Vertex>& list = lists[round & 1];
        const uint32_t top = tops[round & 1], vertices = uint32_t(list.size());
        // What the VIF unpacks
        const Vec4 tag = bits(vertices | 0x8000, 2u << 28 | 4u << 15 | 1u << 14, 0x51, 0);
        u.set_quad(top, bits(vertices, 0, 0, 0));
        u.set_quad(top + 1, tag);
        for (uint32_t n = 0; n < vertices; ++n) {
            u.set_quad(top + 2 + 2 * n, floats(list[n].x, list[n].y, list[n].z, 1));
            u.set_quad(top + 3 + 2 * n, color_of(list[n]));
        }
        u.vu.top = top;
        packets.clear();
        const uint32_t cycles = u.vu.run(round == 0 ? kStart : u.vu.next(), 1u << 16);
        // Before the first vertex 6 + 8 pairs, or a jump with its slot and 8; 33 cycles a vertex; three pairs at the end
        CHECK_EQ(cycles, (round == 0 ? 14 : 10) + 33 * vertices + 3);
        CHECK_EQ(u.vu.next(), kStart + transform.go_on);

        CHECK_EQ(packets.size(), size_t(1));
        const Packet& packet = packets.at(0);
        CHECK_EQ(packet.quadword, top + 0x80);
        CHECK_EQ(packet.quads.size(), size_t(1 + 2 * vertices));
        EXPECT_VECTOR(packet.quads.at(0), tag, "the tag");
        bool outside[3] = {false, false, false};                 // this vertex and the two before it
        for (uint32_t n = 0; n < vertices; ++n) {
            const Vertex& v = list[n];
            float out[4];
            for (unsigned row = 0; row < 4; ++row) out[row] = matrix[row][0] * v.x + matrix[row][1] * v.y + matrix[row][2] * v.z + matrix[row][3];
            outside[2] = outside[1];
            outside[1] = outside[0];
            outside[0] = std::fabs(out[0]) > out[3] || std::fabs(out[1]) > out[3] || std::fabs(out[2]) > out[3];
            const bool hide = outside[0] || outside[1] || outside[2];
            hidden += hide;
            uint32_t place[3];
            for (unsigned lane = 0; lane < 3; ++lane) place[lane] = uint32_t(int32_t((out[lane] / out[3] * scale[lane] + offset[lane]) * (lane < 2 ? 16.0f : 1.0f)));
            const std::string which = "round " + std::to_string(round) + ", vertex " + std::to_string(n);
            EXPECT_VECTOR(packet.quads.at(1 + 2 * n), color_of(v), which + ": colour");
            EXPECT_VECTOR(packet.quads.at(2 + 2 * n), bits(place[0], place[1], place[2], hide ? 0xFFFF8000 : 0x7FFF), which);
        }
    }
    CHECK_EQ(hidden, 2u * (3 + 3));                              // vertex 4 of the first list and the two after it; 0 of the second
}

TEST_MAIN_BEGIN
RUN(lists_of_vertices_become_packets);
TEST_MAIN_END

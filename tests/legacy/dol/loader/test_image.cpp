// A plain image of a GameCube's disc, whole and cut, and the images that are something else.
#include "disc_files.hpp"
#include "nue_test.h"

using namespace nue::legacy::dol;
using namespace nue::legacy::dol::test;

namespace {

TEST_CASE(plain_image) {
    const TemporaryFolder at("nue_dol_loader_image");
    const TestDisc t;
    const Bytes image = t.image();
    at.write("game.iso", image);
    std::string error;
    const std::unique_ptr<Disc> d = open_image(at.name("game.iso"), &error);
    CHECK_STR(error.c_str(), "");
    CHECK(d != nullptr);
    if (!d) return;
    CHECK(same(d->boot(), t.boot) && same(d->bi2(), t.bi2) && same(d->dol(), t.dol) && same(d->fst(), t.fst()));
    CHECK(read(*d, 0, image.size()) == image);
    CHECK(read(*d, 0x18FF0, 0x20) == Bytes(image.begin() + 0x18FF0, image.begin() + 0x19010));
    for (const DiscFile& f : t.files) CHECK(holds(*d, 0, f.path.c_str(), f.bytes));
    // The image is cut behind its last file; the disc goes on.
    Bytes over(image.end() - 16, image.end());
    over.resize(48);
    CHECK(read(*d, image.size() - 16, 48) == over && read(*d, 1459978240 - 32, 32) == Bytes(32));
    bool done = true;
    read(*d, 1459978240, 1, &done);
    CHECK(!done);
}

TEST_CASE(refused) {
    const TemporaryFolder at("nue_dol_loader_images");
    const TestDisc t;
    const Bytes good = t.image();
    const auto refused = [&](const Bytes& image, const char* what) {
        at.write("game.iso", image);
        std::string error;
        const bool open = open_image(at.name("game.iso"), &error) != nullptr;
        if (open || error.find(what) == std::string::npos) std::printf("  \"%s\", not \"%s\"\n", error.c_str(), what);
        CHECK(!open && error.find(what) != std::string::npos);
        CHECK(!open_image(at.name("game.iso"), nullptr));
    };
    const auto with = [&](size_t offset, uint32_t value) {
        Bytes b = good;
        put32(b, offset, value);
        return b;
    };
    refused(with(0, 0x4349534F), "CISO");
    refused(with(0, 0x01C00BB1), "GCZ");
    refused(with(0, 0x57494101), "WIA");
    refused(with(0, 0x52565A01), "RVZ");
    refused(with(0, 0x57424653), "WBFS");
    refused(with(0, 0xAE0F38A2), "TGC");
    refused(TestDisc(true).image(), "Wii's disc, whose content is encrypted");
    refused(with(0x1C, 0), "boot.bin: the numbers");
    refused(Bytes(0x1000), "are no disc");
    refused(Bytes(), "are no disc");
    refused(with(0x424, 0x00F00000), "ends before its file table");
    refused(with(0x420, 0x00F00000), "no whole program at F00000");
    refused(with(TestDisc::kDol + 0x90, 0x00F00000), "no whole program at 3000");
    refused(with(TestDisc::kDol + 0xE0, 0), "DOL: it starts at 00000000");
    refused(with(TestDisc::kFst + 12, 0x01FFFFFF), "fst.bin: the name");
    refused(Bytes(good.begin(), good.end() - 0x2000), "the image ends inside or before the file opening.bnr");
    std::string error;
    CHECK(!open_image(at.name("nothing.iso"), &error) && error.find("cannot be opened") != std::string::npos);
}
}  // namespace

TEST_MAIN_BEGIN
RUN(plain_image);
RUN(refused);
TEST_MAIN_END

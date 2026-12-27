// Takes the C++ of the program `fast` and writes it again as `lost`, with a number for each copy between a local and the context: copy k is not made while g_lost is k. For the test that
// asks whether the comparison of wild_run.cpp notices one that is missing.
//
//   lose_copies <folder of fast.h> <folder for lost.h> <number of files>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <regex>
#include <string>
#include <utility>
#include <vector>

namespace {
std::string read(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
void write(const std::filesystem::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }
std::string renamed(std::string text) {
    for (const auto& [from, to] : {std::pair<std::string, std::string>{"fast_", "lost_"}, std::pair<std::string, std::string>{"\"fast", "\"lost"}})
        for (size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) text.replace(at, from.size(), to);
    return text;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 4) return 2;
    const std::filesystem::path from = argv[1], to = argv[2];
    std::filesystem::create_directories(to);
    std::vector<std::string> copies;
    // "ctx.r3 = r3; " and "r3 = ctx.r3; ", and of one half or one field "ctx.f1.f64 = f1.f64; ". Declarations have no space behind them.
    const std::regex copy(R"((ctx\.(\w+(\.\w+)?) = \2; )|(\b(\w+(\.\w+)?) = ctx\.\5; ))");
    for (int n = 0; n < std::atoi(argv[3]); ++n) {
        const std::string text = renamed(read(from / ("fast." + std::to_string(n) + ".cpp")));
        std::string out;
        auto rest = text.cbegin();
        for (std::sregex_iterator m(text.begin(), text.end(), copy), end; m != end; ++m) {
            out.append(rest, (*m)[0].first);
            const std::string statement = m->str();
            out += "if (g_lost != " + std::to_string(copies.size()) + ") " + statement;
            copies.push_back(statement.substr(0, statement.size() - 2));
            rest = (*m)[0].second;
        }
        out.append(rest, text.cend());
        const size_t include = out.find("using namespace");
        if (include == std::string::npos) return std::fprintf(stderr, "no code in fast.%d.cpp\n", n), 1;
        out.insert(include, "extern int g_lost;\n");
        write(to / ("lost." + std::to_string(n) + ".cpp"), out);
    }
    write(to / "lost.module.cpp", renamed(read(from / "fast.module.cpp")));
    write(to / "ppc_config.h", read(from / "ppc_config.h"));
    std::string names = "inline const char* const kCopyNames[] = {\n";
    for (const std::string& c : copies) names += "    \"" + c + "\",\n";
    write(to / "lost.h", renamed(read(from / "fast.h")) + "\ninline constexpr int kCopies = " + std::to_string(copies.size()) + ";\n" + names + "    \"\"};\n");
    std::printf("%zu copies\n", copies.size());
    return copies.empty() ? 1 : 0;
}

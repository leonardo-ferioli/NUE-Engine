// URLs: apart, together, and one said in relation to another. The relative ones are the examples of RFC 3986, 5.4.
#include "nue_legacy/host_sockets/http.hpp"
#include "nue_test.h"

using namespace nue::legacy::host_sockets;

TEST_CASE(apart) {
    Url u;
    CHECK(parse("HTTPS://me:se%20cret@Example.com:8443/a/b%20c;d?x=1&y=/?@:#part?2", u));
    CHECK_STR(u.scheme.c_str(), "https");
    CHECK_STR(u.user.c_str(), "me");
    CHECK_STR(u.password.c_str(), "se%20cret");
    CHECK_STR(u.host.c_str(), "Example.com");
    CHECK_EQ(u.port, 8443);
    CHECK_STR(u.path.c_str(), "/a/b%20c;d");
    CHECK_STR(u.query.c_str(), "x=1&y=/?@:");
    CHECK_STR(u.fragment.c_str(), "part?2");
    CHECK(parse("http://nue", u));
    CHECK(u.host == "nue" && u.path == "/" && u.port == 0 && u.user.empty() && u.query.empty() && u.fragment.empty());
    CHECK(parse("http://nue:/x", u) && u.port == 0 && u.path == "/x");
    CHECK(parse("http://nue?q", u) && u.host == "nue" && u.path == "/" && u.query == "q");
    CHECK(parse("http://nue#f", u) && u.host == "nue" && u.fragment == "f");
    CHECK(parse("http://a@b@nue/", u) && u.user == "a@b" && u.host == "nue");
    CHECK(parse("http://nue/a@b:c", u) && u.user.empty() && u.path == "/a@b:c");
    CHECK(parse("http://[::1]:80/", u) && u.host == "::1" && u.port == 80);
    CHECK(parse("http://[fe80::1%3]", u) && u.host == "fe80::1%3" && u.port == 0);
    CHECK(parse("ftp+x-1.0://nue:65535", u) && u.scheme == "ftp+x-1.0" && u.port == 65535);
    const Url kept = u;
    for (const char* t : {"", "nue", "nue/x", "://nue", "http:/nue", "http:nue", "http://", "http:///x", "http://:80", "http://me@", "http://nue:65536", "http://nue:0", "http://nue:8o", "http://nue:-1",
             "1http://nue", "ht tp://nue", "http://n ue", "http://nue/a b", "http://nue/a\r\nX: y", "http://nue/\x7f", "http://[::1", "http://[::1]x", "http://[1.2.3.4]", "http://[nue]", "http://[]"}) {
        if (parse(t, u)) { CHECK(false); std::printf("  \"%s\" is no URL\n", t); }
    }
    CHECK(text(u) == text(kept));
}

TEST_CASE(together) {
    for (const char* t : {"http://nue/", "https://me:pw@nue:8443/a?b=c#d", "http://me@nue/", "http://[::1]:80/x", "http://nue/?q"}) {
        Url u;
        CHECK(parse(t, u));
        CHECK_STR(text(u).c_str(), t);
    }
    CHECK(default_port("http") == 80 && default_port("HTTPS") == 443 && default_port("ftp") == 0);
}

TEST_CASE(related) {
    Url base, u;
    CHECK(parse("http://a/b/c/d;p?q", base));
    const struct { const char* said; const char* meant; } all[] = {
        {"g", "http://a/b/c/g"}, {"./g", "http://a/b/c/g"}, {"g/", "http://a/b/c/g/"}, {"/g", "http://a/g"}, {"//g", "http://g/"}, {"?y", "http://a/b/c/d;p?y"}, {"g?y", "http://a/b/c/g?y"},
        {"#s", "http://a/b/c/d;p?q#s"}, {"g#s", "http://a/b/c/g#s"}, {"g?y#s", "http://a/b/c/g?y#s"}, {";x", "http://a/b/c/;x"}, {"g;x", "http://a/b/c/g;x"}, {"g;x?y#s", "http://a/b/c/g;x?y#s"},
        {"", "http://a/b/c/d;p?q"}, {".", "http://a/b/c/"}, {"./", "http://a/b/c/"}, {"..", "http://a/b/"}, {"../", "http://a/b/"}, {"../g", "http://a/b/g"}, {"../..", "http://a/"}, {"../../", "http://a/"},
        {"../../g", "http://a/g"}, {"../../../g", "http://a/g"}, {"../../../../g", "http://a/g"}, {"/./g", "http://a/g"}, {"/../g", "http://a/g"}, {"g.", "http://a/b/c/g."}, {".g", "http://a/b/c/.g"},
        {"g..", "http://a/b/c/g.."}, {"..g", "http://a/b/c/..g"}, {"./../g", "http://a/b/g"}, {"./g/.", "http://a/b/c/g/"}, {"g/./h", "http://a/b/c/g/h"}, {"g/../h", "http://a/b/c/h"},
        {"g;x=1/./y", "http://a/b/c/g;x=1/y"}, {"g;x=1/../y", "http://a/b/c/y"}, {"g?y/./x", "http://a/b/c/g?y/./x"}, {"g?y/../x", "http://a/b/c/g?y/../x"}, {"https://other:1/x", "https://other:1/x"},
        {"//g:81/y//z", "http://g:81/y//z"}};
    for (const auto& x : all) {
        CHECK(resolve(base, x.said, u));
        CHECK_STR(text(u).c_str(), x.meant);
    }
    CHECK(parse("https://me:pw@nue:81/x", base));
    CHECK(resolve(base, "y", u) && text(u) == "https://me:pw@nue:81/y");
    CHECK(resolve(base, "//nue/y", u) && text(u) == "https://nue/y");                       // the password was for the other one
    CHECK(!resolve(base, "mailto:me", u) && !resolve(base, "a b", u) && !resolve(base, "x\r\ny", u) && !resolve(base, "//", u));
}

TEST_MAIN_BEGIN
    RUN(apart);
    RUN(together);
    RUN(related);
TEST_MAIN_END

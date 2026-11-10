#include <gtest/gtest.h>

#include "core/sha256.h"
#include "import/detect.h"

using namespace starspeed;
using core::errc;

TEST(sha256, matches_the_standard_test_vectors) {
    auto hex = [](std::string_view s) {
        return core::sha256_hex({reinterpret_cast<const std::uint8_t*>(s.data()), s.size()});
    };
    EXPECT_EQ(hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    EXPECT_EQ(hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    EXPECT_EQ(hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
              "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
    // 55, 56 and 64 bytes straddle the padding boundaries.
    EXPECT_EQ(hex(std::string(55, 'a')), "9f4390f8d30c2dd92ec9f095b65e2b9ae9b0a925a5258e241c9f1e910f734318");
    EXPECT_EQ(hex(std::string(56, 'a')), "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
    EXPECT_EQ(hex(std::string(64, 'a')), "ffe054fe7ae0cb6dc65c3af9b61d5209f439851db43d0ba5997337df154668eb");
    EXPECT_EQ(hex(std::string(1000000, 'a')), "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0");
}

TEST(detect, refuses_an_empty_directory_and_lists_supported_builds) {
    vfs::vfs files;
    files.mount("empty", std::make_unique<vfs::memory_source>());
    auto d = import::detect_game(files);
    ASSERT_FALSE(d);
    EXPECT_EQ(d.error().code, errc::not_found);
    EXPECT_NE(d.error().message.find("Lightspeed"), std::string::npos);
    EXPECT_NE(d.error().message.find("Hyperspeed"), std::string::npos);
}

TEST(detect, refuses_an_unknown_build_and_says_what_it_found) {
    auto mem = std::make_unique<vfs::memory_source>();
    mem->add("LIGHTSPD.EXE", "not the real program");
    mem->add("hyper.exe", "another release");
    vfs::vfs files;
    files.mount("game", std::move(mem));
    auto d = import::detect_game(files);
    ASSERT_FALSE(d);
    EXPECT_EQ(d.error().code, errc::unsupported);
    EXPECT_NE(d.error().message.find("lightspd.exe"), std::string::npos);
    EXPECT_NE(d.error().message.find("hyper.exe"), std::string::npos);
    EXPECT_NE(d.error().message.find("SHA-256"), std::string::npos);
    EXPECT_NE(d.error().message.find("Supported releases"), std::string::npos);
}

TEST(known_builds, are_well_formed) {
    for (const auto& b : import::known_builds()) {
        EXPECT_EQ(b.exe_sha256.size(), 64u) << b.id;
        EXPECT_EQ(b.ovl_sha256.size(), 64u) << b.id;
        ASSERT_FALSE(b.exe_names.empty()) << b.id;
        for (const auto& n : b.exe_names) EXPECT_EQ(n, vfs::normalise_path(n)) << b.id;  // lower case
    }
}

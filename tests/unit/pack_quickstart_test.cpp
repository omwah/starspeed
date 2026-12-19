// The pack quickstart (docs/modding/experimental/pack-quickstart.md): one short page that a new author follows. It
// exists, is short, and what it points at is there: its links, the example's files and the key codes it names.
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace {

namespace fs = std::filesystem;

const fs::path source = STARSPEED_SOURCE_DIR;
const fs::path page = source / "docs/modding/experimental/pack-quickstart.md";

std::string text_of(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

std::vector<std::string> lines_of(const std::string& text) {
    std::vector<std::string> lines;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

bool name_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '-' ||
           c == '.' || c == '/';
}

} // namespace

TEST(PackQuickstart, ThePageExistsAndIsShort) {
    ASSERT_TRUE(fs::exists(page)) << page;
    const auto lines = lines_of(text_of(page));
    // (Fourteen short sections: the fourteenth, a first room, raised the limit from 200, the page's whole
    // way from nothing to a pack with a room.)
    EXPECT_LT(lines.size(), 230u);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        EXPECT_LE(lines[i].size(), 100u) << "line " << i + 1 << ": " << lines[i];
    }
}

TEST(PackQuickstart, EveryRelativeLinkResolves) {
    ASSERT_TRUE(fs::exists(page));
    const std::string text = text_of(page);
    int found = 0;
    for (std::size_t at = text.find("]("); at != std::string::npos; at = text.find("](", at + 2)) {
        const std::size_t end = text.find(')', at);
        ASSERT_NE(end, std::string::npos);
        std::string target = text.substr(at + 2, end - at - 2);
        if (target.rfind("http", 0) == 0 || target.rfind("mailto:", 0) == 0) continue;
        if (const auto hash = target.find('#'); hash != std::string::npos) target.erase(hash);
        if (target.empty()) continue; // a link within the page
        ++found;
        EXPECT_TRUE(fs::exists(page.parent_path() / target)) << "link to " << target;
    }
    EXPECT_GT(found, 3);
}

TEST(PackQuickstart, EveryExamplePathItNamesExists) {
    ASSERT_TRUE(fs::exists(page));
    const std::string text = text_of(page);
    const std::string key = "packs/examples/";
    int found = 0;
    for (std::size_t at = text.find(key); at != std::string::npos; at = text.find(key, at + 1)) {
        std::size_t end = at;
        while (end < text.size() && name_char(text[end])) ++end;
        std::string path = text.substr(at, end - at);
        while (!path.empty() && (path.back() == '.' || path.back() == '/')) path.pop_back();
        ++found;
        EXPECT_TRUE(fs::exists(source / path)) << path;
    }
    EXPECT_GT(found, 0);
}

TEST(PackQuickstart, EveryKeyCodeItNamesIsInTheControls) {
    ASSERT_TRUE(fs::exists(page));
    const std::string text = text_of(page);
    const std::string controls = text_of(source / "docs/controls.md");
    ASSERT_FALSE(controls.empty());
    std::set<std::string> codes;
    for (std::size_t at = text.find("key:"); at != std::string::npos; at = text.find("key:", at + 1)) {
        std::size_t end = at + 4;
        // A code is a name of letters, digits and underscores, or one punctuation key (`key:.`, `key:,`, `key:_`).
        if (end < text.size() && (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_')) {
            while (end < text.size() && (std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_')) ++end;
        } else if (end < text.size() && text[end] != '`' && text[end] != ' ' && text[end] != '\n') {
            ++end;
        }
        codes.insert(text.substr(at, end - at));
    }
    EXPECT_GE(codes.size(), 4u) << "the page names too few codes for this check to mean anything";
    for (const auto& code : codes) {
        EXPECT_NE(code, "key:") << "a code with no name";
        EXPECT_NE(controls.find("`" + code + "`"), std::string::npos) << code << " is not in docs/controls.md";
    }
}

TEST(PackQuickstart, EveryCodeInTheExamplesRecordingsIsInTheControls) {
    // What the page tells a reader to copy is the example's recordings: their codes must be real too.
    const std::string controls = text_of(source / "docs/controls.md");
    int checked = 0;
    for (const char* pack : {"packs/examples/small-trade", "packs/examples/small-flight", "packs/examples/small-rooms"}) {
        for (const auto& entry : fs::directory_iterator(source / pack / "recordings")) {
            for (const auto& line : lines_of(text_of(entry.path()))) {
                const auto at = line.find(" key:");
                if (line.empty() || line[0] == '#' || at == std::string::npos) continue;
                const std::string code = line.substr(at + 1);
                ++checked;
                EXPECT_NE(controls.find("`" + code + "`"), std::string::npos) << entry.path() << ": " << code;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

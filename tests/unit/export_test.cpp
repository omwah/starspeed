#include "dos16/audio/adlib_data.h"
#include "dos16/formats/adlib_files.h"
#include "dos16/formats/cluster.h"
#include "dos16/import/exporter.h"
#include "fixtures/builders.h"
#include "formats/modern/midi.h"
#include "formats/modern/png.h"
#include "import/port_files.h"
#include "temp_root.h"

#include <bit>
#include <cmath>
#include <gtest/gtest.h>
#include <toml++/toml.hpp>

using namespace starspeed;
using namespace starspeed::fixtures;

namespace {

std::uint32_t be32(const core::byte_vector& b, std::size_t at) {
    return static_cast<std::uint32_t>(b[at]) << 24 | b[at + 1] << 16 | b[at + 2] << 8 | b[at + 3];
}

std::uint32_t crc(const std::uint8_t* p, std::size_t n) {
    std::uint32_t c = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < n; ++i) {
        c ^= p[i];
        for (int k = 0; k < 8; ++k)
            c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
    }
    return ~c;
}

/// A minimal PNG reader for the files this engine writes: checks the chunk
/// CRCs, joins and inflates the stored blocks, and removes the (zero) filters.
struct decoded_png {
    std::uint32_t width = 0, height = 0;
    int color_type = -1;
    core::byte_vector palette;
    core::byte_vector pixels;
};

decoded_png read_png(const core::byte_vector& f) {
    decoded_png out;
    EXPECT_EQ(core::byte_vector(f.begin(), f.begin() + 8),
              (core::byte_vector{0x89, 'P', 'N', 'G', 13, 10, 26, 10}));
    core::byte_vector idat;
    for (std::size_t pos = 8; pos < f.size();) {
        const std::uint32_t len = be32(f, pos);
        const std::string type(f.begin() + static_cast<long>(pos) + 4,
                               f.begin() + static_cast<long>(pos) + 8);
        EXPECT_EQ(be32(f, pos + 8 + len), crc(&f[pos + 4], 4 + len)) << type;
        const auto* data = &f[pos + 8];
        if (type == "IHDR") {
            out.width = be32(f, pos + 8);
            out.height = be32(f, pos + 12);
            out.color_type = data[9];
            EXPECT_EQ(data[8], 8); // bit depth
        } else if (type == "PLTE") {
            out.palette.assign(data, data + len);
        } else if (type == "IDAT") {
            idat.insert(idat.end(), data, data + len);
        }
        pos += 12 + len;
    }
    // zlib header, stored blocks, adler32.
    EXPECT_EQ(idat[0], 0x78);
    core::byte_vector raw;
    std::size_t p = 2;
    for (bool last = false; !last;) {
        last = idat[p] & 1;
        EXPECT_EQ(idat[p] & 6, 0); // stored
        const std::size_t n = idat[p + 1] | idat[p + 2] << 8;
        EXPECT_EQ(static_cast<std::uint16_t>(idat[p + 3] | idat[p + 4] << 8),
                  static_cast<std::uint16_t>(~n));
        raw.insert(raw.end(), idat.begin() + static_cast<long>(p) + 5,
                   idat.begin() + static_cast<long>(p + 5 + n));
        p += 5 + n;
    }
    std::uint32_t a = 1, b = 0;
    for (auto v : raw)
        a = (a + v) % 65521, b = (b + a) % 65521;
    EXPECT_EQ(be32(idat, p), (b << 16 | a));
    const int channels = out.color_type == 6 ? 4 : 1;
    const std::size_t row = out.width * channels;
    EXPECT_EQ(raw.size(), (row + 1) * out.height);
    for (std::uint32_t y = 0; y < out.height; ++y) {
        EXPECT_EQ(raw[y * (row + 1)], 0);
        out.pixels.insert(out.pixels.end(), raw.begin() + static_cast<long>(y * (row + 1) + 1),
                          raw.begin() + static_cast<long>((y + 1) * (row + 1)));
    }
    return out;
}

content::image gradient(int w, int h, content::pixel_format fmt) {
    content::image i;
    i.width = w, i.height = h, i.format = fmt;
    i.pixels.resize(static_cast<std::size_t>(w) * h * i.bytes_per_pixel());
    for (std::size_t k = 0; k < i.pixels.size(); ++k)
        i.pixels[k] = static_cast<std::uint8_t>(k * 7);
    return i;
}

} // namespace

TEST(png, writes_rgba) {
    const auto img = gradient(5, 3, content::pixel_format::rgba8);
    auto png = formats::encode_png(img);
    ASSERT_TRUE(png);
    const auto d = read_png(*png);
    EXPECT_EQ(d.width, 5u);
    EXPECT_EQ(d.height, 3u);
    EXPECT_EQ(d.color_type, 6);
    EXPECT_EQ(d.pixels, img.pixels);
}

TEST(png, writes_palette_and_grayscale) {
    auto img = gradient(4, 4, content::pixel_format::indexed8);
    auto gray = formats::encode_png(img);
    ASSERT_TRUE(gray);
    EXPECT_EQ(read_png(*gray).color_type, 0);
    EXPECT_EQ(read_png(*gray).pixels, img.pixels);

    content::palette pal;
    pal.colors[3] = {10, 20, 30};
    img.pal = pal;
    auto indexed = formats::encode_png(img);
    ASSERT_TRUE(indexed);
    const auto d = read_png(*indexed);
    EXPECT_EQ(d.color_type, 3);
    ASSERT_EQ(d.palette.size(), 768u);
    EXPECT_EQ(d.palette[9], 10);
    EXPECT_EQ(d.palette[10], 20);
    EXPECT_EQ(d.pixels, img.pixels);
}

TEST(png, splits_large_images_into_several_stored_blocks) {
    const auto img = gradient(400, 300, content::pixel_format::rgba8); // 480 KB > 64 KB
    auto png = formats::encode_png(img);
    ASSERT_TRUE(png);
    EXPECT_EQ(read_png(*png).pixels, img.pixels);
}

TEST(png, rejects_bad_images) {
    EXPECT_FALSE(formats::encode_png({}));
    content::image bad;
    bad.width = 2, bad.height = 2;
    EXPECT_FALSE(formats::encode_png(bad)); // no pixels
}

namespace {
/// Two nodes over five texts: node 0 says the first and offers a list line and a button; node 1
/// says nothing and offers one button. The last text is no node's.
bytes make_dialogue() {
    const bytes pool = [] {
        bytes p;
        for (const char* text : {"Well\rmet.", "ASK", "LEAVE", "BYE", "spare\r\nline"})
            put_text(p, text), p.push_back(0);
        return p;
    }();
    // Where the texts begin: 0, 10, 14, 20, 24.
    bytes f;
    put16(f, 2);
    for (const int w : {10, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 14, 0xFFFF, 0, 1, 1})
        put16(f, static_cast<std::uint32_t>(w));
    for (const int w : {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 20, 0xFFFF, 0xFFFF, 0, 1})
        put16(f, static_cast<std::uint32_t>(w));
    put16(f, static_cast<std::uint32_t>(pool.size() - 1)); // the last terminator follows the pool
    f.insert(f.end(), pool.begin(), pool.end());
    return f;
}

bytes make_text_list() {
    bytes f;
    for (const int w : {2, 0, 4, 7})
        put16(f, static_cast<std::uint32_t>(w));
    put_text(f, "One"), f.push_back(0), put_text(f, "Two"), f.push_back(0);
    return f;
}

bytes make_clusters() {
    content::cluster c;
    c.systems.resize(2);
    c.systems[1].name = "Second";
    c.systems[1].x = -5;
    c.systems[1].species = 4;
    return formats::write_cluster(c);
}

/// A driver file with one audible tune: its data segment starts four paragraphs into the program.
audio::sequencer_layout driver_layout() {
    audio::sequencer_layout l;
    l.data_paragraph = 4;
    l.instruments = 0x50;
    l.channel_operators = 0x100;
    l.operator_registers = 0x120;
    l.note_frequencies = 0x140;
    l.level_registers = 0x160;
    l.rhythm_flags = 0x170;
    l.random_seed = 0x180;
    l.vibrato_seed = 0x182;
    l.sweep_frequency = 0x184;
    l.silence = 0x50 + 2 * 0x2C; // two instruments come before it
    l.effects = 2;
    return l;
}

bytes make_driver() {
    constexpr int header = 32, data = header + 4 * 16;
    bytes f(data + 0x400, 0);
    f[0] = 'M', f[1] = 'Z', f[8] = header / 16, f[header + 0x2A] = 4;
    auto image = [&](int at, int v) {
        f[static_cast<std::size_t>(data + at)] = static_cast<std::uint8_t>(v);
    };
    for (const int op : {0x50, 0x50 + 0x16}) { // instrument 0: quick to sound, held
        image(op + 0, 15), image(op + 4, 1), image(op + 9, 1), image(op + 0xD, 1);
    }
    image(0x50 + 0x16 + 6, 0x3F);
    for (int ch = 0; ch < 9; ++ch)
        image(0x100 + ch * 2, ch), image(0x101 + ch * 2, ch + 3), image(0x160 + ch, 0x43 + ch);
    for (int op = 0; op < 24; ++op)
        image(0x120 + op, op);
    for (int note = 0; note < 12; ++note)
        image(0x140 + note * 2, 0x80 + note * 8), image(0x141 + note * 2, 1);
    int at = 0x200; // instrument 0, full volume, a note of a quarter of a second, the end
    for (const int v : {0xFC, 0, 0xF9, 0x3F, 48, 18, 0xFD})
        image(at++, v);
    at = 0x220; // a note, then a note of no ticks, which stops the voice
    for (const int v : {0xF8, 2, 0xFF, 48, 18, 0, 0, 9, 9})
        image(at++, v);
    return f;
}

import::adlib_description driver_description() {
    import::adlib_description d{driver_layout(), {}};
    audio::script_op start;
    start.what = audio::script_op::kind::start;
    start.seq = 0x200;
    d.scripts.effects = {{}, {start}};
    return d;
}

bytes make_bank() {
    bytes f{1, 0};
    put_text(f, "ADLIB-");
    put16(f, 1), put16(f, 1), put32(f, 28), put32(f, 40);
    f.resize(28);
    put16(f, 0), f.push_back(1), put_text(f, "BASS", 9);
    f.insert(f.end(), {0, 0});
    for (int v = 0; v < 26; ++v)
        f.push_back(static_cast<std::uint8_t>(v));
    f.insert(f.end(), {1, 2});
    return f;
}

/// A song whose first voice plays one note and whose others are empty.
bytes make_song() {
    bytes f;
    auto word = [&](int v) { put16(f, static_cast<std::uint32_t>(v)); };
    auto real = [&](float v) { put32(f, std::bit_cast<std::uint32_t>(v)); };
    auto name = [&] { f.resize(f.size() + 15); };
    word(0), word(4);
    f.resize(44);
    word(4), word(4);
    f.resize(182);
    name(), real(120), word(1), word(0), real(1.5F);
    for (int v = 0; v < 11; ++v) {
        name();
        if (v == 0)
            word(8), word(40), word(8);
        else
            word(0);
        name(), word(v == 0);
        if (v == 0)
            word(0), put_text(f, "BASS", 9), f.insert(f.end(), 3, 0);
        name(), word(0);
        name(), word(0);
    }
    return f;
}

std::string text_of(const core::byte_vector& b) {
    return {b.begin(), b.end()};
}

/// A palette catalog with one member, which defines colours 6 and 7.
bytes make_palettes() {
    bytes member;
    tagged_block(member, "M0", bytes{6, 7, 1, 2, 3, 63, 0, 21});
    bytes f;
    put16(f, 1);
    put_text(f, "US3D.PAL", 12);
    for (const std::size_t w : {std::size_t{0}, member.size(), std::size_t{26}})
        put32(f, static_cast<std::uint32_t>(w));
    f.insert(f.end(), member.begin(), member.end());
    return f;
}

vfs::vfs make_game() {
    auto mem = std::make_unique<vfs::memory_source>();
    mem->add("BACK.PIC", make_pic(8, 4, bytes(32, 3)));
    pan_spec ps;
    ps.sprites = {bytes(16, 5), bytes(16, 6)};
    ps.four_bit = {false, true};
    ps.control_paragraphs = bytes(16, 9);
    mem->add("TALK.PAN", make_pan(ps));
    ps.bg_type = 1;
    ps.bg_pixels = bytes(64, 2);
    mem->add("BIG.PAN", make_pan(ps));
    mem->add("TEXT.FNT", make_fnt());
    mem->add("PAL.CAT", make_cat());
    mem->add("SHIP.ZDT", make_packed_file(bytes(300, 4)));
    mem->add("SPEECH.BIN", "Hello there, traveller");
    mem->add("COLOURS.CAT", make_palettes());
    mem->add("TRI.ZDT", make_packed_file(make_model_catalog()));
    mem->add("TALK1.BIN", make_dialogue());
    mem->add("WORDS.BIN", make_text_list());
    mem->add("STARS.BIN", make_clusters());
    mem->add("SOUND.LT", "x");
    mem->add("ASOUND.LT", make_driver());
    mem->add("RSOUND.LT", "x");
    mem->add("BANK.BNK", make_bank());
    mem->add("TUNE.ROL", make_song());
    mem->add("BAD.ROL", "x");
    mem->add("EMPTY.PIC", bytes{});
    mem->add("BROKEN.PIC", bytes{'M', '0', 2, 0, 5, 1});
    mem->add("README.TXT", "ignored");
    vfs::vfs v;
    v.mount("game", std::move(mem));
    return v;
}
} // namespace

TEST(export_pack, converts_each_kind_of_file) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    auto report = import::export_pack(game, det, out);
    ASSERT_TRUE(report) << report.error().message;

    auto has = [&](const char* path) { return out.files.contains(path); };
    EXPECT_TRUE(has("images/back.png"));
    EXPECT_TRUE(has("animations/talk/pan.toml"));
    EXPECT_TRUE(has("animations/talk/control.bin"));
    EXPECT_TRUE(has("animations/talk/sprite_00.png"));
    EXPECT_TRUE(has("animations/talk/sprite_01.png"));
    EXPECT_FALSE(has("animations/talk/background.png"));
    EXPECT_TRUE(has("animations/big/background.png"));
    EXPECT_TRUE(has("fonts/text_1.png"));
    EXPECT_TRUE(has("fonts/text_1.toml"));
    EXPECT_FALSE(has("fonts/text_2.png")); // the empty slot
    EXPECT_TRUE(has("palettes/A.PAL.bin"));
    EXPECT_TRUE(has("palettes/B.PAL.bin"));
    EXPECT_EQ(out.files["models/ship.bin"], bytes(300, 4));
    EXPECT_EQ(out.files["models/ship.zdt"], make_packed_file(bytes(300, 4)));
    EXPECT_TRUE(has("pack.toml"));

    // The converted picture is a valid PNG with the right pixels.
    const auto d = read_png(out.files["images/back.png"]);
    EXPECT_EQ(d.width, 8u);
    EXPECT_EQ(d.pixels, bytes(32, 3));
    EXPECT_EQ(d.color_type, 3);

    // Nothing was invented for unsupported or broken files; each is reported.
    auto skipped_with = [&](const std::string& what) {
        for (const auto& s : report->skipped) {
            if (s.find(what) != std::string::npos)
                return true;
        }
        return false;
    };
    EXPECT_TRUE(skipped_with("speech.bin: not a cluster"));
    EXPECT_TRUE(skipped_with("ship.zdt: unpacked, but not converted"));
    EXPECT_TRUE(skipped_with("pal.cat: A.PAL: no palette"));
    EXPECT_TRUE(skipped_with("sound.lt: a sound driver the importer does not know"));
    EXPECT_TRUE(skipped_with("rsound.lt: the sound driver for the Roland MT-32"));
    EXPECT_TRUE(
        skipped_with("asound.lt: the AdLib sound driver, of which there is no description"));
    EXPECT_TRUE(skipped_with("bad.rol: song"));
    EXPECT_TRUE(skipped_with("empty.pic: the file is empty"));
    EXPECT_TRUE(skipped_with("broken.pic"));
    EXPECT_FALSE(skipped_with("readme.txt"));
    EXPECT_FALSE(has("images/broken.png"));
}

TEST(export_pack, describes_animations_in_toml) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto& t = out.files["animations/talk/pan.toml"];
    const std::string text(t.begin(), t.end());
    EXPECT_NE(text.find("width = 320"), std::string::npos);
    EXPECT_NE(text.find("sprite_bits = [ 8, 4 ]"), std::string::npos);
}

TEST(export_pack, writes_dialogue_as_text) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto doc = toml::parse(text_of(out.files["text/dialogue/talk1.toml"]));
    const auto first = doc["node"][0];
    EXPECT_EQ(first["says"].value<std::string>(), "Well\nmet.");
    EXPECT_EQ(first["says_text"].value<int>(), 0);
    EXPECT_EQ(first["options"][0].value<std::string>(), "ASK");
    EXPECT_EQ(first["options"][1].value<std::string>(), "LEAVE");
    EXPECT_EQ(first["option_texts"][1].value<int>(), 2);
    EXPECT_EQ(first["list_options"].value<int>(), 1);
    EXPECT_FALSE(doc["node"][1]["says"]);
    EXPECT_EQ(doc["node"][1]["options"][0].value<std::string>(), "BYE");
    EXPECT_EQ(doc["other_text"][0]["number"].value<int>(), 4);
    EXPECT_EQ(doc["other_text"][0]["text"].value<std::string>(), "spare\nline");
}

TEST(export_pack, tells_text_lists_and_clusters_apart_by_their_layout) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto words = toml::parse(text_of(out.files["text/words.toml"]));
    EXPECT_EQ(words["text"][1]["text"].value<std::string>(), "Two");
    const auto stars = toml::parse(text_of(out.files["clusters/stars.toml"]));
    EXPECT_EQ(stars["system"][1]["name"].value<std::string>(), "Second");
    EXPECT_EQ(stars["system"][1]["x"].value<int>(), -5);
    EXPECT_EQ(stars["system"][1]["species"].value<int>(), 4);
}

TEST(export_pack, writes_models_as_obj_with_their_colours) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto obj = text_of(out.files["models/tri/object_00.obj"]);
    EXPECT_NE(obj.find("mtllib tri.mtl\nv 10 0 0\nv 0 10 0\nv -10 -10 0\n"), std::string::npos);
    // The loop is turned to run anticlockwise about the face's normal.
    EXPECT_NE(obj.find("g part0\nusemtl face_07\nf 3 2 1\n"), std::string::npos) << obj;
    EXPECT_NE(text_of(out.files["models/tri/tri.mtl"])
                  .find("newmtl face_07\n# palette colour 7\nKd 1.0000 0.0000 0.3333\n"),
              std::string::npos);
    // The two levels of detail share one model, written once.
    EXPECT_FALSE(out.files.contains("models/tri/object_00_level_1.obj"));
    const auto doc = toml::parse(text_of(out.files["models/tri/model.toml"]));
    EXPECT_EQ(doc["object"][0]["level"][1]["file"].value<std::string>(), "object_00.obj");
    EXPECT_EQ(doc["object"][0]["level"][1]["limit"].value<int>(), 0x8001);
    const auto colours = toml::parse(text_of(out.files["palettes/US3D.PAL.toml"]));
    EXPECT_EQ(colours["first"].value<int>(), 6);
    EXPECT_EQ(colours["colours"][1].value<std::string>(), "#ff0055");
}

TEST(export_pack, writes_the_drivers_tables_and_renders_its_effects) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    import::export_options options;
    options.music_seconds = options.effect_seconds = 2;
    options.adlib = driver_description();
    ASSERT_TRUE(import::export_pack(game, det, out, options));
    const auto effects = toml::parse(text_of(out.files["sound/adlib/effects.toml"]));
    EXPECT_FALSE(effects["effect"][0]["file"]); // it does nothing
    EXPECT_EQ(effects["effect"][1]["file"].value<std::string>(), "effect_01.wav");
    const auto& wav = out.files["sound/adlib/effect_01.wav"];
    ASSERT_GT(wav.size(), 10000u);
    EXPECT_EQ(std::string(wav.begin(), wav.begin() + 4), "RIFF");
    const auto sequences = toml::parse(text_of(out.files["sound/adlib/sequences.toml"]));
    EXPECT_EQ(sequences["sequence"][0]["steps"][0].value<std::string>(), "instrument 0");
    EXPECT_EQ(sequences["sequence"][0]["steps"][2].value<std::string>(), "note 48 18");
    EXPECT_EQ(sequences["sequence"][0]["steps"][3].value<std::string>(), "end");
    const auto instruments = toml::parse(text_of(out.files["sound/adlib/instruments.toml"]));
    EXPECT_EQ(instruments["instrument"].as_array()->size(), 2u);
    EXPECT_EQ(instruments["instrument"][0]["carrier"]["level"].value<int>(), 0x3F);
}

TEST(adlib_data, a_note_of_no_ticks_ends_a_sequence) {
    std::string error;
    const auto data = audio::driver_data(make_driver(), driver_layout(), error);
    ASSERT_FALSE(data.empty()) << error;
    const auto steps = audio::read_sequence_steps(data, 0x220);
    ASSERT_EQ(steps.size(), 3u);
    EXPECT_EQ(steps[0].what, audio::sequence_step::kind::volume_slide);
    EXPECT_EQ(steps[0].values, (std::vector<int>{2, -1}));
    EXPECT_EQ(steps[2].values, (std::vector<int>{0, 0}));
}

TEST(export_pack, writes_ad_libs_banks_and_songs_as_text) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto bank = toml::parse(text_of(out.files["sound/bank_bank.toml"]));
    EXPECT_EQ(bank["instrument"][0]["name"].value<std::string>(), "BASS");
    EXPECT_EQ(bank["instrument"][0]["carrier"]["key_scale_level"].value<int>(), 13);
    EXPECT_EQ(bank["instrument"][0]["carrier"]["waveform"].value<int>(), 2);
    const auto song = toml::parse(text_of(out.files["sound/tune_song.toml"]));
    EXPECT_EQ(song["tempo"].value<double>(), 120.0);
    EXPECT_EQ(song["voice"][0]["notes"][0][0].value<int>(), 40);
    EXPECT_EQ(song["voice"][0]["instruments"][0][1].value<std::string>(), "BASS");
    EXPECT_EQ(song["voice"].as_array()->size(), 11u);
}

/// A MIDI file read back: each track's events with their times in the file's ticks.
struct midi_read {
    struct event {
        std::uint32_t time = 0;
        int status = 0, first = 0, second = 0; ///< a meta event's type is `first`
        std::string text;                      ///< a meta event's bytes
    };
    int format = 0, division = 0;
    std::vector<std::vector<event>> tracks;

    /// The events of one status (its high nibble), from every track.
    std::vector<event> of(int status) const {
        std::vector<event> out;
        for (const auto& t : tracks)
            for (const auto& e : t)
                if ((e.status & 0xF0) == status && e.status != 0xFF)
                    out.push_back(e);
        return out;
    }
    std::vector<event> meta(int type) const {
        std::vector<event> out;
        for (const auto& t : tracks)
            for (const auto& e : t)
                if (e.status == 0xFF && e.first == type)
                    out.push_back(e);
        return out;
    }
};

midi_read read_midi(const core::byte_vector& b) {
    midi_read out;
    std::size_t at = 0;
    auto byte = [&] { return static_cast<int>(b.at(at++)); };
    auto number = [&](int n) {
        std::uint32_t v = 0;
        while (n-- > 0)
            v = v << 8 | static_cast<std::uint32_t>(byte());
        return v;
    };
    auto quantity = [&] {
        std::uint32_t v = 0;
        int c = 0;
        do {
            c = byte();
            v = v << 7 | static_cast<std::uint32_t>(c & 0x7F);
        } while (c & 0x80);
        return v;
    };
    EXPECT_EQ(number(4), 0x4D546864u);
    EXPECT_EQ(number(4), 6u);
    out.format = static_cast<int>(number(2));
    const auto count = number(2);
    out.division = static_cast<int>(number(2));
    for (std::uint32_t t = 0; t < count; ++t) {
        EXPECT_EQ(number(4), 0x4D54726Bu);
        const auto size = number(4);
        const std::size_t end = at + size;
        std::vector<midi_read::event> events;
        std::uint32_t time = 0;
        while (at < end) {
            midi_read::event e;
            e.time = time += quantity();
            e.status = byte();
            EXPECT_TRUE(e.status & 0x80);
            e.first = byte();
            if (e.status == 0xFF) {
                for (auto n = quantity(); n > 0; --n)
                    e.text.push_back(static_cast<char>(byte()));
            } else if ((e.status & 0xF0) != 0xC0 && (e.status & 0xF0) != 0xD0) {
                e.second = byte();
            }
            events.push_back(std::move(e));
        }
        EXPECT_EQ(at, end);
        EXPECT_FALSE(events.empty());
        EXPECT_EQ(events.back().first, 0x2F); // the end of the track
        out.tracks.push_back(std::move(events));
    }
    EXPECT_EQ(at, b.size());
    return out;
}

TEST(midi, writes_tracks_that_read_back) {
    std::vector<formats::midi_track> tracks(2);
    tracks[0].tempo(0, 500000);
    tracks[0].text(200000, 0x06, "far");
    tracks[1].channel(0, 0xC0, 2, 80);
    tracks[1].channel(0, 0x90, 2, 60, 127);
    tracks[1].bend(5, 2, -8192);
    tracks[1].channel(200, 0x80, 2, 60);
    const auto m = read_midi(formats::encode_midi(480, tracks, 300000));
    EXPECT_EQ(m.format, 1);
    EXPECT_EQ(m.division, 480);
    ASSERT_EQ(m.tracks.size(), 2u);
    EXPECT_EQ(m.meta(0x06).at(0).time, 200000u);
    EXPECT_EQ(m.meta(0x06).at(0).text, "far");
    EXPECT_EQ(m.of(0xE0).at(0).first, 0);
    EXPECT_EQ(m.of(0xE0).at(0).second, 0);
    EXPECT_EQ(m.of(0x80).at(0).time, 200u);
    EXPECT_EQ(m.tracks[1].back().time, 300000u);
}

/// The synthetic driver's first tune, as the export writes it.
midi_read exported_tune(const import::export_options& options) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    EXPECT_TRUE(import::export_pack(game, det, out, options));
    return read_midi(out.files["sound/adlib/effect_01.mid"]);
}

TEST(export_pack, writes_the_drivers_tunes_as_midi) {
    import::export_options options;
    options.adlib = driver_description();
    // An effect is a tune if it sets the music's beat.
    audio::script_op tune;
    tune.what = audio::script_op::kind::tune, tune.a = 4;
    auto& script = options.adlib->scripts.effects[1];
    script.insert(script.begin(), tune);
    const auto m = exported_tune(options);
    ASSERT_EQ(m.tracks.size(), 2u); // the markers, and the one voice that plays
    EXPECT_EQ(m.meta(0x51).at(0).text, std::string("\x07\xA1\x20", 3));
    EXPECT_EQ(m.meta(0x03).at(0).text, "instrument 0 (voice 0)");
    const auto on = m.of(0x90);
    ASSERT_EQ(on.size(), 1u);
    EXPECT_EQ(on[0].time, 0u);
    EXPECT_EQ(on[0].status, 0x90);
    // The driver's lowest note is its first frequency number in the chip's lowest octave: key 14.
    EXPECT_EQ(on[0].first, 14 + 48);
    // Its frequency numbers are not in equal temperament: the bend says how far off this one is.
    const double hertz = (0x180 * 3'579'545.0 / 72.0) / (1 << 16);
    const double off = 69 + 12 * std::log2(hertz / 440.0) - 62;
    const auto bend = m.of(0xE0).at(0);
    EXPECT_NEAR(((bend.second << 7 | bend.first) - 8192) * 12.0 / 8192, off, 0.002);
    // 18 steps of 16 ticks, and then the tune has come round.
    EXPECT_EQ(m.of(0x80).at(0).time, 18u * 16);
    const auto markers = m.meta(0x06);
    ASSERT_EQ(markers.size(), 3u);
    EXPECT_EQ(markers[1].text, "loopStart");
    EXPECT_EQ(markers[2].text, "loopEnd");
    EXPECT_EQ(markers[2].time - markers[1].time, 18u * 16);
}

TEST(export_pack, follows_a_tune_into_the_parts_its_cues_begin) {
    using K = audio::script_op::kind;
    auto d = driver_description();
    audio::script_op tune, start, schedule, later;
    tune.what = K::tune, tune.a = 4;
    start.what = K::start, start.seq = 0x200;
    schedule.what = K::schedule, schedule.a = 0;
    later.what = K::start, later.seq = 0x220;
    d.scripts.effects = {{}, {tune, start}, {schedule}};
    d.scripts.callbacks = {{later}};
    import::export_options options;
    options.adlib = d;
    options.later_cues = {{1, {2}}};
    const auto m = exported_tune(options);
    const auto markers = m.meta(0x06);
    ASSERT_GE(markers.size(), 2u);
    EXPECT_EQ(markers[0].text, "the tune");
    const auto second = std::find_if(markers.begin(), markers.end(),
                                     [](const auto& e) { return e.text == "cue 2"; });
    ASSERT_NE(second, markers.end());
    // The second part's sequence plays its note twice more (its repeat) and stops the voice.
    const auto on = m.of(0x90);
    const auto after =
        std::count_if(on.begin(), on.end(), [&](const auto& e) { return e.time >= second->time; });
    EXPECT_GE(after, 1);
    EXPECT_EQ(m.of(0x80).size(), on.size());
}

TEST(export_pack, writes_ad_lib_songs_as_midi) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    const auto m = read_midi(out.files["sound/tune_song.mid"]);
    ASSERT_EQ(m.tracks.size(), 2u);
    // 120 beats a minute, half as fast again from the start.
    const auto tempo = m.meta(0x51);
    ASSERT_EQ(tempo.size(), 1u);
    EXPECT_EQ(tempo[0].text, std::string("\x05\x16\x15", 3));
    EXPECT_EQ(m.meta(0x03).at(0).text, "BASS (voice 0)");
    ASSERT_EQ(m.of(0x90).size(), 1u);
    EXPECT_EQ(m.of(0x90)[0].first, 40);
    // Eight of the song's ticks, four to a beat.
    EXPECT_EQ(m.of(0x80).at(0).time, 2u * 480);
}

TEST(adlib_files, refuse_a_song_or_bank_cut_short) {
    auto song = make_song();
    song.pop_back();
    EXPECT_FALSE(formats::parse_song(song));
    auto bank = make_bank();
    bank.pop_back();
    EXPECT_FALSE(formats::parse_instrument_bank(bank));
}

TEST(export_pack, adds_the_callers_files) {
    const auto game = make_game();
    import::memory_writer out;
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    import::export_options options;
    options.files = {{"dialog/x.json", "{}"}};
    ASSERT_TRUE(import::export_pack(game, det, out, options));
    EXPECT_EQ(text_of(out.files["dialog/x.json"]), "{}");
}

TEST(port_files, holds_the_graphs_of_the_dialogue_files_present) {
    auto mem = std::make_unique<vfs::memory_source>();
    mem->add("FEL1.BIN", "x");
    vfs::vfs game;
    game.mount("game", std::move(mem));
    const auto options = tools::port_files(game, import::known_builds()[0]);
    ASSERT_TRUE(options.adlib);
    std::vector<std::string> paths;
    for (const auto& f : options.files)
        paths.push_back(f.path);
    EXPECT_EQ(paths,
              (std::vector<std::string>{"sound.json", "dialog/species.json", "dialog/fel.json"}));
}

TEST(export_pack, writes_to_a_directory) {
    namespace fs = std::filesystem;
    const fs::path dir = starspeed::test_files::temp_root() / "starspeed_export_test";
    fs::remove_all(dir);
    const auto game = make_game();
    import::directory_writer out(dir);
    import::detection det{&import::known_builds()[0], "lightspd.exe"};
    ASSERT_TRUE(import::export_pack(game, det, out));
    EXPECT_TRUE(fs::exists(dir / "images" / "back.png"));
    EXPECT_TRUE(fs::exists(dir / "pack.toml"));
    fs::remove_all(dir);
}

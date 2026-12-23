// Achievements in play: the emulator's lists read from a made-up memory, when a charm shows and goes,
// and where it hangs. Included by test_main.cpp.
#pragma once

#include "app/PlayCharms.hpp"

namespace play_charms_tests {

namespace ch = pv::app::charms;

struct Memory {
    std::vector<uint8_t> bytes = std::vector<uint8_t>(0x4000);
    static constexpr uint64_t kBase = 0x100000;
    template <class T>
    void put(uint64_t at, T v) { std::memcpy(bytes.data() + (at - kBase), &v, sizeof v); }
    ch::ReadAt reader() const {
        return [this](uint64_t at, void* out, size_t size) {
            if (at < kBase || at - kBase + size > bytes.size()) return false;
            std::memcpy(out, bytes.data() + (at - kBase), size);
            return true;
        };
    }
};

// Which program runs is asked anew for every game started.
// A new emulator in runtime.json without its addresses here: its games play, but the strap charms stay
// off (an unknown build is never read). Find the addresses again before the pin moves.
inline void test_pinned_builds_known() {
    app::RuntimePins pins;
    std::string err;
    CHECK(app::parse_runtime_pins(platform::read_text(fs::path(games_json_path).parent_path() / "runtime.json"), &pins, &err));
    for (const std::string& program : {pins.executable, pins.dolphin.executable}) {
        const app::PinnedArchive* a = pins.archive_of(program);
        std::string sha;
        if (a)
            for (const auto& [rel, hash] : a->files)
                if (rel == program) sha = hash;
        CHECK(sha.size() == 64);
        const bool known = ch::known_build(sha) != nullptr;
        if (!known) printf("  %s %s is not in PlayCharms.cpp's builds\n", program.c_str(), sha.c_str());
        CHECK(known);
    }
}

inline void test_identify() {
    const std::string retroarch = "81c11b6f24932bf7918f05eee8928035bff3887335fd2a081507c75e9d94d06a";
    const std::string dolphin = "7d686bbe88539a0373ec2f0c29d6a810263ecd23a06ace89df9ed02101f3a2a2";
    std::map<fs::path, std::string> on_disk; // empty: cannot be read
    int bases = 0;
    auto start = [&](const fs::path& p) {
        return ch::identify(p, [&](const fs::path& f) { return on_disk[f]; }, [&] { bases++; return (uint64_t)0x1000; });
    };
    const fs::path a = "runtime/retroarch.exe", b = "runtime/dolphin/Dolphin.exe";
    on_disk[a] = retroarch;
    on_disk[b] = dolphin;
    const ch::Program one = start(a), two = start(b); // two games at once, each with its own
    CHECK(one.readable() && one.build == ch::known_build(retroarch) && one.base == 0x1000);
    CHECK(two.readable() && two.build == ch::known_build(dolphin));
    // Another program at the same path (an update): not read, and its memory is not even asked for.
    bases = 0;
    on_disk[a] = std::string(64, 'a');
    CHECK(!start(a).readable() && !start(a).build && bases == 0);
    CHECK(one.readable()); // the game still running keeps what it was started with
    // A repair that failed left nothing to read; the next one worked, with the app open all along.
    on_disk[a].clear();
    CHECK(!start(a).readable() && bases == 0);
    on_disk[a] = retroarch;
    CHECK(start(a).readable() && bases == 1);
    // A known build whose place in memory cannot be asked.
    CHECK(!ch::identify(a, [&](const fs::path& f) { return on_disk[f]; }, [] { return (uint64_t)0; }).readable());
}

inline void test_read() {
    const ch::Build* known = ch::known_build("81c11b6f24932bf7918f05eee8928035bff3887335fd2a081507c75e9d94d06a");
    CHECK(known && !ch::known_build("") && !ch::known_build("81c1"));
    CHECK(ch::known_build("7d686bbe88539a0373ec2f0c29d6a810263ecd23a06ace89df9ed02101f3a2a2"));
    if (!known) return;
    ch::Build b = *known;
    b.client_at = 0x10;
    Memory m;
    const uint64_t k = Memory::kBase, client = k + 0x100, game = k + 0x200, one = k + 0x400, two = k + 0x500, list = k + 0x600, list2 = k + 0xA00;
    m.put<uint64_t>(k + 0x10, client);
    m.put<uint64_t>(client, game);
    m.put<uint32_t>(game, 723);
    m.put<uint64_t>(game + b.game_subsets, one);
    m.put<uint32_t>(one + b.subset_count, 3);
    m.put<uint64_t>(one + b.subset_list, list);
    m.put<uint64_t>(one + b.subset_next, two);
    m.put<uint32_t>(two + b.subset_count, 1);
    m.put<uint64_t>(two + b.subset_list, list2);
    auto item = [&](uint64_t at, uint32_t id, uint8_t state, uint8_t category, uint64_t trigger) {
        m.put<uint32_t>(at + b.item_id, id);
        m.put<uint8_t>(at + b.item_state, state);
        m.put<uint8_t>(at + b.item_category, category);
        m.put<uint64_t>(at + b.item_trigger, trigger);
        m.put<uint8_t>(at + b.item_unlocked, state == 2 ? 3 : 0);
    };
    auto trigger = [&](uint64_t at, uint32_t value, uint32_t target, uint8_t state) {
        m.put<uint32_t>(at + b.trigger_value, value);
        m.put<uint32_t>(at + b.trigger_target, target);
        m.put<uint8_t>(at + b.trigger_state, state);
    };
    item(list, 11, 1, 1, k + 0x1000);
    item(list + b.item_size, 12, 2, 1, 0);                   // unlocked: its trigger is gone
    item(list + 2 * b.item_size, 13, 1, 2, k + 0x1040);      // unofficial: left out
    item(list2, 21, 1, 1, k + 0x1080);
    trigger(k + 0x1000, 57, 129, 2);
    trigger(k + 0x1080, 0xFFFFFFFFu, 8, 6);
    std::vector<ch::Live> out;
    CHECK(ch::read_live(m.reader(), k, b, 723, &out) && out.size() == 3);
    if (out.size() == 3) {
        CHECK(out[0].id == 11 && out[0].active && !out[0].primed && out[0].value == 57 && out[0].target == 129);
        CHECK(out[1].id == 12 && !out[1].active && out[1].unlocked == 3 && out[0].unlocked == 0);
        CHECK(out[2].id == 21 && out[2].primed && out[2].target == 0); // no count yet
    }
    trigger(k + 0x1000, 57, 129, 1); // waiting: its count means nothing yet
    CHECK(ch::read_live(m.reader(), k, b, 723, &out) && out[0].target == 0);
    // Another game, no game, a list that makes no sense, a chain without an end.
    CHECK(!ch::read_live(m.reader(), k, b, 724, &out) && out.empty());
    CHECK(!ch::read_live(m.reader(), k, b, 0, &out));
    m.put<uint32_t>(two + b.subset_count, 5000);
    CHECK(!ch::read_live(m.reader(), k, b, 723, &out) && out.empty());
    m.put<uint32_t>(two + b.subset_count, 1);
    m.put<uint64_t>(two + b.subset_next, one);
    CHECK(!ch::read_live(m.reader(), k, b, 723, &out));
    m.put<uint64_t>(two + b.subset_next, 0);
    m.put<uint64_t>(list2 + b.item_trigger, 0x10);
    CHECK(!ch::read_live(m.reader(), k, b, 723, &out));
    m.put<uint64_t>(client, 0);
    CHECK(!ch::read_live(m.reader(), k, b, 723, &out));
}

inline void test_gained() {
    auto one = [](uint32_t id, uint8_t unlocked) {
        ch::Live l;
        l.id = id, l.active = !unlocked, l.unlocked = unlocked;
        return l;
    };
    CHECK(ch::gained({}, {one(1, 3), one(2, 0)}).empty()); // the first look: nothing is new
    const auto g = ch::gained({one(1, 3), one(2, 0), one(3, 1), one(4, 0)}, {one(1, 3), one(2, 1), one(3, 3), one(4, 0)});
    CHECK(g.size() == 2 && g[0].id == 2 && !g[0].hardcore && g[1].id == 3 && g[1].hardcore);
    CHECK(ch::gained({one(1, 3)}, {}).empty() && ch::gained({one(1, 3)}, {one(1, 0)}).empty());
}

inline void test_counts() {
    CHECK(ch::worth_showing(57, 58, 129, false) && ch::worth_showing(0, 1, 3, false) && ch::worth_showing(2, 3, 3, false));
    CHECK(!ch::worth_showing(0, 57, 129, false) && !ch::worth_showing(20, 57, 129, false)); // a save loaded
    CHECK(!ch::worth_showing(58, 57, 129, false) && !ch::worth_showing(3, 4, 3, false) && !ch::worth_showing(1, 2, 0, false));
    // Ten thousand steps: once a percent.
    CHECK(!ch::worth_showing(100, 101, 10000, false) && ch::worth_showing(199, 200, 10000, false));
    CHECK(!ch::worth_showing(10, 11, 400, true) && ch::worth_showing(11, 12, 400, true));
}

inline ch::Live live(uint32_t id, bool primed, uint32_t value = 0, uint32_t target = 0, bool active = true) {
    ch::Live l;
    l.id = id, l.active = active, l.primed = primed, l.value = value, l.target = target;
    return l;
}

inline void test_tracker() {
    auto run = [](ch::Tracker& t, const std::vector<ch::Live>& now, double seconds) {
        for (double s = 0; s < seconds - 0.001; s += 0.1) t.step(0.1), t.look(now);
    };
    ch::Tracker t;
    // A flicker is not told; a challenge that lasts is: its name first, then the badge alone.
    run(t, {live(1, false)}, 1);
    run(t, {live(1, true)}, 0.1);
    run(t, {live(1, false)}, 0.5);
    CHECK(t.charms().empty());
    run(t, {live(1, true)}, 1);
    CHECK(t.charms().size() == 1 && t.charms()[0].kind == ch::Kind::Primed && t.charms()[0].words());
    run(t, {live(1, true)}, 6);
    CHECK(t.charms().size() == 1 && !t.charms()[0].words());
    // Lost: it says so, then goes. On again meanwhile: the challenge is back.
    run(t, {live(1, false)}, 1);
    CHECK(t.charms().size() == 1 && t.charms()[0].kind == ch::Kind::Over);
    run(t, {live(1, true)}, 0.5);
    CHECK(t.charms().size() == 1 && t.charms()[0].kind == ch::Kind::Primed && t.charms()[0].words());
    run(t, {live(1, false)}, 4);
    CHECK(t.charms().empty());
    // Unlocked: it goes at once, never "over".
    run(t, {live(1, true)}, 2);
    run(t, {live(1, false, 0, 0, false)}, 0.2);
    CHECK(t.charms().size() == 1 && t.charms()[0].kind == ch::Kind::Primed && t.charms()[0].out >= 0);
    run(t, {live(1, false, 0, 0, false)}, 1);
    CHECK(t.charms().empty());
    // A count: nothing for the first look nor a save's load; each step keeps one charm up.
    ch::Tracker c;
    run(c, {live(5, false, 0, 129)}, 1);
    run(c, {live(5, false, 57, 129)}, 1);
    CHECK(c.charms().empty());
    run(c, {live(5, false, 58, 129)}, 3);
    run(c, {live(5, false, 59, 129)}, 3);
    CHECK(c.charms().size() == 1 && c.charms()[0].kind == ch::Kind::Counting && c.charms()[0].value == 59 && c.charms()[0].out < 0);
    run(c, {live(5, false, 59, 129)}, 2);
    CHECK(c.charms().empty());
    // A save loads: many counts move, one of them by one, in the same look or a look apart. None is told; the
    // next real step is.
    for (const bool apart : {false, true}) {
        ch::Tracker l;
        run(l, {live(1, false, 0, 26), live(2, false, 0, 100), live(3, false, 0, 24)}, 1);
        if (apart) run(l, {live(1, false, 1, 26), live(2, false, 0, 100), live(3, false, 0, 24)}, 0.1);
        run(l, {live(1, false, 1, 26), live(2, false, 17, 100), live(3, false, 5, 24)}, 2);
        CHECK(l.charms().empty());
        run(l, {live(1, false, 2, 26), live(2, false, 17, 100), live(3, false, 5, 24)}, 0.3);
        CHECK(l.charms().empty());
        run(l, {live(1, false, 2, 26), live(2, false, 17, 100), live(3, false, 5, 24)}, 0.3);
        CHECK(l.charms().size() == 1 && l.charms()[0].id == 1 && l.charms()[0].value == 2);
    }
    // Many challenges and a count: three show, the count among them; the game gone, all go.
    ch::Tracker m;
    std::vector<ch::Live> many;
    for (uint32_t i = 1; i <= 6; i++) many.push_back(live(i, true));
    many.push_back(live(9, false, 1, 8));
    run(m, many, 1);
    many.back().value = 2;
    run(m, many, 0.5);
    int more = 0;
    const auto shown = m.shown(&more);
    CHECK(shown.size() == 3 && more == 4);
    CHECK(std::any_of(shown.begin(), shown.end(), [&](size_t i) { return m.charms()[i].id == 9; }));
    run(m, {}, 1);
    CHECK(m.charms().empty());
}

inline void test_hang() {
    using R = pv::app::StageRect;
    auto apart = [](const R& a, const R& b) { return a.x + a.w <= b.x || b.x + b.w <= a.x || a.y + a.h <= b.y || b.y + b.h <= a.y; };
    const R page{0, 120, 1280, 600}, shell{376, 166, 530, 574};
    // Beside the handheld: a challenge on the left, a count on the right.
    const R left = ch::hang({176, 200}, shell, 210, false, page, {shell}, 10), right = ch::hang({176, 200, true}, shell, 210, false, page, {shell}, 10);
    CHECK(left.w > 0 && left.x + left.w < shell.x && left.y == 210 && right.x > shell.x + shell.w);
    // A second one keeps clear of the first; the first stays where it is.
    const R second = ch::hang({176, 200}, shell, 210, false, page, {shell, left}, 10);
    CHECK(second.w > 0 && apart(second, left));
    CHECK(ch::hang({176, 200, false, left}, shell, 210, false, page, {shell}, 10).x == left.x);
    // Its words gone, it still hangs from the same cord.
    const R small = ch::hang({72, 110, false, left}, shell, 210, false, page, {shell}, 10);
    CHECK(small.w == 72 && std::abs(small.x + 36 - (left.x + 88)) <= 1);
    // Four handhelds in a row: under them. No room at all: nowhere.
    std::vector<R> row;
    for (int i = 0; i < 4; i++) row.push_back({16.0 + i * 316, 250, 300, 260});
    const R under = ch::hang({150, 150}, row[1], 280, false, page, row, 10);
    CHECK(under.w > 0 && under.y >= 510 && under.x >= row[1].x && under.x + under.w <= row[1].x + row[1].w);
    CHECK(ch::hang({150, 150}, {0, 120, 1280, 600}, 200, false, page, {{0, 120, 1280, 600}}, 10).w == 0);
    // One place beside it: the next hangs lower along the same edge, the one after under it, on a shorter
    // cord when only that fits.
    const R edge{90, 240, 350, 340}, wall{450, 0, 830, 720};
    std::vector<R> taken{edge, wall};
    const R one = ch::hang({60, 96}, edge, 280, false, page, taken, 10);
    taken.push_back(one);
    const R two = ch::hang({60, 96}, edge, 280, false, page, taken, 10);
    taken.push_back(two);
    CHECK(one.x == two.x && two.y >= one.y + one.h + 10 && two.y + two.h <= edge.y + edge.h);
    const R low{0, 700, 1280, 20};
    taken.push_back(low);
    CHECK(ch::hang({60, 110}, edge, 280, false, page, taken, 10).w == 0);
    ch::Wish shorter{60, 110};
    shorter.shorter = 20;
    const R three = ch::hang(shorter, edge, 280, false, page, taken, 10);
    CHECK(three.w == 60 && three.h == 90 && three.y == edge.y + edge.h + 10);
    shorter.was = three;
    const R kept = ch::hang(shorter, edge, 280, false, page, taken, 10);
    CHECK(kept.x == three.x && kept.y == three.y && kept.h == 90);
    // Fullscreen: in the black beside the picture, clear of a toast there; nowhere without a margin.
    const R full{0, 0, 1920, 1080}, pic{360, 0, 1200, 1080};
    const R f = ch::hang({176, 200}, pic, 0, true, full, {pic}, 10);
    CHECK(f.w > 0 && f.x + f.w <= 360 && f.y == 0);
    const R toast{20, 12, 320, 200}, moved = ch::hang({176, 200, false, f}, pic, 0, true, full, {pic, toast}, 10);
    CHECK(moved.w > 0 && apart(moved, toast) && apart(moved, pic));
    CHECK(ch::hang({72, 110}, {40, 0, 1840, 1080}, 0, true, full, {{40, 0, 1840, 1080}}, 10).w == 0);
}

// The list is asked for once when it is missing, a few times more when that fails, never while another look runs.
inline void test_list_ask() {
    ch::ListAsk a;
    CHECK(!a.due(false, false, 5));
    CHECK(!a.due(true, true, 5));
    CHECK(a.due(true, false, 5));
    CHECK(!a.due(true, false, 6) && !a.due(true, false, 64.9));
    CHECK(a.due(true, false, 65));
    CHECK(!a.due(false, false, 200));
    CHECK(a.due(true, false, 200));
    CHECK(!a.due(true, false, 1000));
}

inline void test_play_charms() {
    test_list_ask();
    test_read();
    test_gained();
    test_counts();
    test_tracker();
    test_hang();
}

} // namespace play_charms_tests

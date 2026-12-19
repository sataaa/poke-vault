// link-check ra-sets <data folder> <rom md5> -- what the service's set list holds for one ROM, read
// with the account saved in that data folder (a copy, never the app's own). Read only: the set list
// and the account's unlock lists, nothing that starts a session or awards anything. It writes the
// answer's shape (set types, titles, counts) to ra-sets-shape.txt in that folder and the set list
// itself to ra-sets-reply.json; neither holds the token or the account name. Remove both after use.
#define NOMINMAX
#include <windows.h>

#include <algorithm>
#include <cstdio>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "app/AchievementProgress.hpp"
#include "app/Achievements.hpp"
#include "app/Json.hpp"
#include "platform/Fs.hpp"
#include "platform/Http.hpp"

namespace {

using namespace pv;

std::string whole(const app::Json& j) {
    if (j.is_number()) return std::to_string((long long)j.as_number());
    return j.as_string("");
}

} // namespace

int ra_sets_main(int argc, char** argv) {
    if (argc < 4) {
        fprintf(stderr, "usage: link-check ra-sets <data folder (a copy)> <rom md5>\n");
        return 2;
    }
    const std::filesystem::path root = std::filesystem::u8path(argv[2]);
    const std::string md5 = argv[3];
    std::string err;
    std::optional<app::cheevos::Account> acc = app::cheevos::load_account(app::cheevos::account_file(root), &err);
    if (!acc || !acc->valid()) {
        fprintf(stderr, "no saved account in that folder (%s)\n", err.c_str());
        return 1;
    }
    platform::HttpAbort abort;
    auto post = [&](std::string form) {
        app::cheevos::request_gap(abort, 600);
        platform::HttpReply h = platform::http_post_form(app::cheevos::kLoginUrl, form, app::cheevos::kUserAgent, abort, 20000,
                                                         app::cheevos::kAnswerMax);
        app::cheevos::wipe(form);
        return h;
    };
    auto clean = [&](std::string s) { return app::cheevos::redact(app::cheevos::redact(std::move(s), acc->token), acc->user); };
    std::string out;
    auto say = [&](const std::string& line) {
        out += line + "\n";
        printf("%s\n", line.c_str());
    };
    const platform::HttpReply h = post(app::cheevos::sets_form(*acc, md5));
    say("achievementsets: HTTP " + std::to_string(h.status) + ", " + std::to_string(h.body.size()) + " bytes");
    platform::write_text_atomic(root / "ra-sets-reply.json", clean(h.body), &err);
    const app::Json j = app::Json::parse(h.body, &err);
    if (!err.empty() || !j.is_object()) {
        say("not JSON: " + err);
        platform::write_text_atomic(root / "ra-sets-shape.txt", clean(out), &err);
        app::cheevos::wipe(acc->token);
        return 1;
    }
    std::string keys;
    for (const auto& [k, v] : j.members()) keys += " " + k;
    say("top-level keys:" + keys);
    say("Success " + std::string(j["Success"].as_bool(false) ? "true" : "false") + ", GameId " + whole(j["GameId"]) + ", Title '" +
        j["Title"].as_string("") + "'");
    struct SetIds {
        std::string game;
        std::set<uint32_t> ids;
    };
    std::vector<SetIds> sets;
    for (const app::Json& s : j["Sets"].items()) {
        std::string skeys;
        for (const auto& [k, v] : s.members()) skeys += " " + k;
        SetIds si;
        si.game = whole(s["GameId"]);
        int published = 0, other = 0;
        uint32_t lo = 0xFFFFFFFF, hi = 0;
        for (const app::Json& a : s["Achievements"].items()) {
            const uint32_t id = (uint32_t)a["ID"].as_number(0);
            (whole(a["Flags"]) == "3" ? published : other)++;
            si.ids.insert(id);
            lo = std::min(lo, id), hi = std::max(hi, id);
        }
        say("set: Type '" + s["Type"].as_string("") + "', Title '" + s["Title"].as_string("") + "', AchievementSetId " +
            whole(s["AchievementSetId"]) + ", GameId " + si.game + ", " + std::to_string(published) + " published + " + std::to_string(other) +
            " other, ids " + std::to_string(lo) + ".." + std::to_string(hi) + "; keys:" + skeys);
        sets.push_back(std::move(si));
    }
    // The account's unlock lists, by game id: which sets' ids each one holds (counts only).
    std::set<std::string> games;
    for (const SetIds& s : sets)
        if (!s.game.empty()) games.insert(s.game);
    games.insert(whole(j["GameId"]));
    for (const std::string& g : games) {
        for (bool hc : {false, true}) {
            const platform::HttpReply u = post(app::cheevos::unlocks_form(*acc, (uint32_t)std::stoul(g), hc));
            std::vector<uint32_t> ids;
            std::string d;
            const auto r = app::cheevos::read_unlocks_reply(u.status, u.body, ids, &d);
            std::string per;
            for (size_t i = 0; i < sets.size(); i++) {
                int n = 0;
                for (uint32_t id : ids) n += sets[i].ids.count(id) ? 1 : 0;
                per += " set" + std::to_string(i) + "=" + std::to_string(n);
            }
            say("unlocks g=" + g + (hc ? " hardcore" : " softcore") + ": result " + std::to_string((int)r) + ", " + std::to_string(ids.size()) +
                " id(s); in sets:" + per);
        }
    }
    platform::write_text_atomic(root / "ra-sets-shape.txt", clean(out), &err);
    app::cheevos::wipe(acc->token);
    return 0;
}

// The Game Boy Advance link: which games may link, the plan for a cable between two of them, the
// netplay command line (the client only ever connects to 127.0.0.1), RetroArch's log lines about
// the link, the link core's config (achievements and the account never in it), the core options,
// the "played linked" mark in the save library (kept by a reload, a restore, a recovered copy and a
// restored deleted save) and what the mark means for hardcore. Made-up saves only. Included by
// test_main.cpp after gen3_tests.hpp.
#pragma once

#include "app/Gen3Link.hpp"
#include "app/RetroArchConfig.hpp"

namespace gen3link_tests {

using namespace pv;

inline std::string value(const app::Settings& s, const std::string& key) {
    for (const auto& [k, v] : s)
        if (k == key) return v;
    return "<none>";
}

inline void test_gen3_link_rules() {
    g_test = "gen3 link rules";
    using namespace app;
    for (const char* id : {"pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"}) CHECK(gen3_link_game(id));
    for (const char* id : {"pokered", "pokecrystal", "pokestadium", ""}) CHECK(!gen3_link_game(id));
    CHECK(is_link_core("gpsp") && !is_link_core("mgba") && is_gba_core("gpsp") && is_gba_core("mgba"));

    // Families: a Game Boy game and a Game Boy Advance game never link.
    CHECK(same_link_family("pokefirered", "pokeleafgreen") && same_link_family("pokeruby", "pokeemerald"));
    CHECK(same_link_family("pokered", "pokegold"));
    CHECK(!same_link_family("pokeemerald", "pokered") && !same_link_family("pokered", "pokeemerald"));
    const LinkGame fr{1, "pokefirered", true}, lg{2, "pokeleafgreen", true}, red{3, "pokered", true}, em{4, "pokeemerald", true};
    const std::vector<Cable> none;
    using Ids = std::vector<uint64_t>;
    CHECK((link_partners({fr, lg, red, em}, none, 1) == Ids{2, 4}));
    CHECK((link_partners({fr, lg, red, em}, none, 3).empty()));
    CHECK(linkable(fr) && linkable(red));
    // A Game Boy cart never starts connected to a Game Boy Advance game, nor the reverse; a Game Boy
    // Advance cart starts connected to another Game Boy Advance game.
    CHECK(start_connected_refusal("pokeblue", &em, none, false) == LinkRefusal::OtherFamily);
    CHECK(start_connected_refusal("pokeruby", &red, none, false) == LinkRefusal::OtherFamily);
    CHECK(start_connected_refusal("pokesapphire", &red, none, false) == LinkRefusal::OtherFamily);
    CHECK(start_connected_refusal("pokeleafgreen", &fr, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokeruby", &em, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokesapphire", &em, none, false) == LinkRefusal::None);
    CHECK(start_connected_refusal("pokeruby", &em, none, true) == LinkRefusal::Cap);
    CHECK(start_connected_refusal("pokeruby", nullptr, none, false) == LinkRefusal::FocusNotLinkable);
    const LinkGame em_off{4, "pokeemerald", false}, stadium{5, "pokestadium", true};
    CHECK(start_connected_refusal("pokeruby", &em_off, none, false) == LinkRefusal::FocusNotLinkable);
    CHECK(start_connected_refusal("pokeruby", &stadium, none, false) == LinkRefusal::FocusNotLinkable);
    const std::vector<Cable> em_linked{Cable{9, 4, 2, true, true}};
    CHECK(start_connected_refusal("pokeruby", &em, em_linked, false) == LinkRefusal::FocusHasCable);
    CHECK(start_connected_refusal("pokestadium", &em, none, false) == LinkRefusal::NotLinkable);

    // plan_gen3_start: the cart hosts at once on gpSP, the running game restarts and joins it.
    {
        const Gen3Side emerald{4, "pokeemerald", true, false, true};
        Gen3StartPlan p = plan_gen3_start("pokeruby", emerald, true);
        CHECK(p.refusal == Gen3Refusal::None && p.cart == NetplayRole::Host && p.partner == NetplayRole::Client);
        CHECK(plan_gen3_start("pokesapphire", emerald, true).refusal == Gen3Refusal::None);
        CHECK(plan_gen3_start("pokered", emerald, true).refusal == Gen3Refusal::NotGen3);
        CHECK(plan_gen3_start("pokeruby", Gen3Side{3, "pokered", true, false, true}, true).refusal == Gen3Refusal::NotGen3);
        Gen3Side z = emerald;
        z.live = false;
        CHECK(plan_gen3_start("pokeruby", z, true).refusal == Gen3Refusal::NotLive);
        CHECK(plan_gen3_start("pokeruby", Gen3Side{0, "pokeemerald", true, false, true}, true).refusal == Gen3Refusal::NotLive);
        z = emerald;
        z.has_cable = true;
        CHECK(plan_gen3_start("pokeruby", z, true).refusal == Gen3Refusal::HasCable);
        CHECK(plan_gen3_start("pokeruby", emerald, false).refusal == Gen3Refusal::NoCore);
        z = emerald;
        z.commands = false;
        CHECK(plan_gen3_start("pokeruby", z, true).refusal == Gen3Refusal::NoBlockRule);
        // Refused: nobody hosts, nobody restarts.
        p = plan_gen3_start("pokeruby", emerald, false);
        CHECK(p.cart == NetplayRole::None && p.partner == NetplayRole::None);
        // The arguments of the two roles the plan gives: -H for the host, -C 127.0.0.1 for the client.
        p = plan_gen3_start("pokeruby", emerald, true);
        CHECK((netplay_arguments(p.cart, 51234) == std::vector<std::string>{"-H", "--port", "51234", "--nick", "host"}));
        CHECK((netplay_arguments(p.partner, 51234) ==
               std::vector<std::string>{"-C", "127.0.0.1", "--port", "51234", "--nick", "client"}));
        // The link entry once the cart (handheld 7) has started beside Emerald (handheld 4).
        const Gen3Pair pair = gen3_start_pair(p, 7, 4);
        CHECK(pair.host == 7 && pair.client == 4);
        const Gen3Pair none_pair = gen3_start_pair(plan_gen3_start("pokeruby", emerald, false), 7, 4);
        CHECK(none_pair.host == 0 && none_pair.client == 0);
        CHECK(gen3_start_pair(p, 0, 4).host == 0 && gen3_start_pair(p, 4, 4).host == 0);

        // The wait for the link: from the host on gpSP, or, when a cart hosts, from the partner
        // started again on gpSP (its save, quit and new start do not count against it).
        CHECK(link_wait_starts(true, false, false) && !link_wait_starts(false, true, false));
        CHECK(!link_wait_starts(true, false, true) && link_wait_starts(true, true, true) && !link_wait_starts(false, true, true));
        LinkView lv;
        LinkSideView host_on, client_restarting;
        host_on.on_link = true;
        host_on.state = NetplayState::Listening;
        lv.since_yes = kLinkTalkTimeout + 30; // the cart has listened that long; the partner still restarts
        lv.since_host_run = -1;               // not started: the partner is not back yet
        CHECK(gen3_link_step(lv, host_on, client_restarting) == LinkStep::Keep);
        lv.since_yes = kLinkOuterTimeout + 1; // the outer bound still ends it
        CHECK(gen3_link_step(lv, host_on, client_restarting) == LinkStep::Failed);
        lv.since_yes = 20;
        lv.since_host_run = kLinkTalkTimeout + 1; // once started, the usual wait
        CHECK(gen3_link_step(lv, host_on, client_restarting) == LinkStep::Failed);
    }

    // can_take_cable: a GBA game links when its link is possible (gpSP there, block rule verified).
    CableSide a;
    a.game = 1;
    a.id = "pokefirered";
    a.live = true;
    CHECK(!can_take_cable(a));
    a.link_possible = true;
    CHECK(can_take_cable(a));
    CableSide b = a;
    b.game = 2;
    b.id = "pokeleafgreen";
    a.has_cable = true;
    CHECK(!can_take_cable(a));
    a.has_cable = false;
    // plan_relink never plans a GBA pair (gen3_link_refusal does), nor a Game Boy game with a GBA one.
    CHECK(plan_relink(a, b).refused);
    CableSide r;
    r.game = 3;
    r.id = "pokeyellow";
    r.live = r.has_port = true;
    CHECK(plan_relink(a, r).refused && plan_relink(r, a).refused);

    // gen3_link_refusal: the matrix of what stops a link.
    Gen3Side x{1, "pokefirered", true, false, true}, y{2, "pokeleafgreen", true, false, true};
    CHECK(gen3_link_refusal(x, y, true) == Gen3Refusal::None);
    CHECK(gen3_link_refusal(x, Gen3Side{3, "pokered", true, false, true}, true) == Gen3Refusal::NotGen3);
    CHECK(gen3_link_refusal(Gen3Side{3, "pokered", true, false, true}, x, true) == Gen3Refusal::NotGen3);
    CHECK(gen3_link_refusal(x, x, true) == Gen3Refusal::Same);
    Gen3Side z = y;
    z.live = false;
    CHECK(gen3_link_refusal(x, z, true) == Gen3Refusal::NotLive);
    z = y;
    z.has_cable = true;
    CHECK(gen3_link_refusal(x, z, true) == Gen3Refusal::HasCable);
    CHECK(gen3_link_refusal(x, y, false) == Gen3Refusal::NoCore);
    z = y;
    z.commands = false;
    CHECK(gen3_link_refusal(x, z, true) == Gen3Refusal::NoBlockRule);
    // Two of the same game may link (two FireRed saves).
    CHECK(gen3_link_refusal(x, Gen3Side{2, "pokefirered", true, false, true}, true) == Gen3Refusal::None);

    // When the link ends, a partner still on gpSP comes back on mGBA, never while the app closes.
    CHECK(partner_returns(true, true, false, false));
    CHECK(!partner_returns(true, true, false, true));
    CHECK(!partner_returns(true, true, true, false));
    CHECK(!partner_returns(false, true, false, false));
    CHECK(!partner_returns(true, false, false, false));
}

inline void test_gen3_netplay() {
    g_test = "gen3 netplay";
    using namespace app;
    using V = std::vector<std::string>;
    CHECK((netplay_arguments(NetplayRole::Host, 51234) == V{"-H", "--port", "51234", "--nick", "host"}));
    CHECK((netplay_arguments(NetplayRole::Client, 51234) == V{"-C", "127.0.0.1", "--port", "51234", "--nick", "client"}));
    CHECK(netplay_arguments(NetplayRole::None, 51234).empty());
    CHECK(netplay_arguments(NetplayRole::Client, 0).empty() && netplay_arguments(NetplayRole::Host, 0).empty());
    // The client connects to loopback and nothing else, whatever the port.
    for (uint16_t p : {1, 55435, 65535}) {
        const V c = netplay_arguments(NetplayRole::Client, p);
        CHECK(c.size() == 6 && c[1] == "127.0.0.1");
        for (const std::string& a : netplay_arguments(NetplayRole::Host, p)) CHECK(a.find('.') == std::string::npos);
    }

    // RetroArch 1.22.2's log lines (from the linked runs).
    const std::string host_start = "[INFO] [Netplay] You have joined as player 1\n[WARN] [Netplay] Host is running a different game.\n";
    const std::string host_join = "[INFO] [Netplay] Connection slot 0\n[INFO] [Netplay] Got connection from: \"client\"\n"
                                  "[INFO] [Netplay] client has joined as player 2 (ping: 53 ms)\n";
    const std::string host_left = "[INFO] [Netplay] \"client\" has disconnected\n";
    CHECK(netplay_state_in_log(NetplayRole::Host, host_start, NetplayState::Waiting) == NetplayState::Listening);
    CHECK(host_listening(NetplayState::Listening) && host_listening(NetplayState::Joined));
    CHECK(!host_listening(NetplayState::Waiting) && !host_listening(NetplayState::Failed) && !host_listening(NetplayState::Left));
    // The host cannot listen: failed, whatever came before but a partner.
    for (const char* line : {"[ERROR] [Netplay] Failed to set up netplay sockets.\n", "[ERROR] [Netplay] Failed to listen on both IPv6 and IPv4.\n",
                             "[ERROR] [Netplay] Failed to set a hosting address.\n"}) {
        CHECK(netplay_state_in_log(NetplayRole::Host, line, NetplayState::Waiting) == NetplayState::Failed);
        CHECK(netplay_state_in_log(NetplayRole::Host, host_start + line, NetplayState::Waiting) == NetplayState::Failed);
    }
    CHECK(netplay_state_in_log(NetplayRole::Host, host_join, NetplayState::Waiting) == NetplayState::Joined);
    CHECK(netplay_state_in_log(NetplayRole::Host, host_left, NetplayState::Joined) == NetplayState::Left);
    CHECK(netplay_state_in_log(NetplayRole::Host, host_start + host_join + host_left, NetplayState::Waiting) == NetplayState::Left);
    const std::string client_join = "[INFO] [Override] Redirecting save file to \"x\\saves\\.netplay\\a.srm\".\n"
                                    "[WARN] [Netplay] Host is running a different game.\n[INFO] [Netplay] Connected to: \"host\"\n"
                                    "[INFO] [Netplay] You have joined as player 2 (ping: 10 ms)\n";
    CHECK(netplay_state_in_log(NetplayRole::Client, client_join, NetplayState::Waiting) == NetplayState::Joined);
    CHECK(netplay_state_in_log(NetplayRole::Client, "[INFO] [Netplay] Netplay disconnected\n", NetplayState::Joined) ==
          NetplayState::Left);
    CHECK(netplay_state_in_log(NetplayRole::Client, "[ERROR] [Netplay] Failed to connect to host.\n", NetplayState::Waiting) ==
          NetplayState::Failed);
    CHECK(netplay_state_in_log(NetplayRole::Client, "[INFO] [Netplay] Netplay disconnected\n", NetplayState::Waiting) == NetplayState::Failed);
    // Lines of other parts, or no role, change nothing.
    CHECK(netplay_state_in_log(NetplayRole::Host, "[INFO] something has disconnected\n", NetplayState::Joined) == NetplayState::Joined);
    CHECK(netplay_state_in_log(NetplayRole::None, host_join, NetplayState::Waiting) == NetplayState::Waiting);

    // session_hardcore(wants, on the link core): the player's wish, never on gpSP. A save that was
    // linked is not asked about: it goes back to hardcore on mGBA like any other.
    struct Row { bool wants, link_core, hardcore; };
    for (const Row r : {Row{true, false, true}, Row{true, true, false}, Row{false, false, false}, Row{false, true, false}})
        CHECK(session_hardcore(r.wants, r.link_core) == r.hardcore);

    // The file RetroArch keeps the save in: the last redirect its log names.
    const std::string client_log =
        "[INFO] [Override] Redirecting save file to \"D:\\s\\saves\\.netplay\\a.srm\".\n"
        "[INFO] [Environ] SET_NETPACKET_INTERFACE.\n"
        "[INFO] [Override] Redirecting save file to \"D:\\s\\saves\\a.srm\".\n"
        "[INFO] [Override] Redirecting save state to \"D:\\s\\states\\a.state\".\n";
    CHECK(save_file_in_log(client_log) == "D:\\s\\saves\\a.srm");
    CHECK(save_file_in_log(client_log.substr(0, client_log.find("[INFO] [Environ]"))) == "D:\\s\\saves\\.netplay\\a.srm");
    CHECK(save_file_in_log("[INFO] nothing\n").empty());
    CHECK(save_file_in_log("[INFO] [Override] Redirecting save file to \"D:\\cut").empty());
}

inline void test_gen3_link_config() {
    g_test = "gen3 link config";
    app::RetroArchSession s;
    s.runtime = "C:/rt";
    s.dir = "C:/data/sessions/pokefirered-1";
    s.core = "gpsp";
    s.command_port = 50001;
    s.keys = {'X', 'Z', 0x10, 0x0D, 0x27, 0x25, 0x26, 0x28};
    // A signed-in player's hardcore account: never in the link core's config.
    s.account = app::SessionAccount{"someplayername", "sekrit-token", true, false};
    const app::Settings c = app::retroarch_settings(s);
    const std::string text = app::retroarch_cfg(s);
    CHECK(value(c, "cheevos_enable") == "false" && value(c, "cheevos_hardcore_mode_enable") == "false");
    CHECK(value(c, "cheevos_username") == "<none>" && value(c, "cheevos_token") == "<none>");
    CHECK(text.find("sekrit-token") == std::string::npos && text.find("someplayername") == std::string::npos);
    // Nothing online: no announce, no relay server, no NAT traversal, no spectators; the game runs on
    // when its window is not in front.
    CHECK(value(c, "netplay_public_announce") == "false" && value(c, "netplay_use_mitm_server") == "false");
    CHECK(value(c, "netplay_mitm_server") == "" && value(c, "netplay_nat_traversal") == "false");
    CHECK(value(c, "netplay_allow_slaves") == "false" && value(c, "pause_nonactive") == "false");
    CHECK(value(c, "network_cmd_enable") == "true" && value(c, "network_remote_enable") == "false");
    // On mGBA a save plays in hardcore when the player wants it (linked before or not); on gpSP never.
    {
        app::RetroArchSession m = s;
        m.core = "mgba";
        m.account->hardcore = app::session_hardcore(true, false);
        CHECK(value(app::retroarch_settings(m), "cheevos_hardcore_mode_enable") == "true");
        m.account->hardcore = app::session_hardcore(true, true);
        CHECK(value(app::retroarch_settings(m), "cheevos_hardcore_mode_enable") == "false");
    }
    // A Game Boy Advance's L and R, as on mGBA.
    CHECK(value(c, "input_player1_l") == "a" && value(c, "input_player1_r") == "s");
    // gpSP's options: the cable mode, its own BIOS; none of mGBA's.
    const app::Settings o = app::core_option_settings(s);
    CHECK(value(o, "gpsp_serial") == "mul_poke" && value(o, "gpsp_bios") == "builtin");
    {
        app::RetroArchSession w = s; // with an event cartridge: the Wireless Adapter
        w.wireless = true;
        CHECK(value(app::core_option_settings(w), "gpsp_serial") == "rfu");
    }
    CHECK(value(o, "gpsp_boot_mode") == "game" && value(o, "gpsp_rtc") == "auto");
    CHECK(value(o, "mgba_use_bios") == "<none>" && value(o, "gambatte_gb_link_mode") == "<none>");
    // The same account on mGBA is written (the guard is the core's, not the game's).
    app::RetroArchSession m = s;
    m.core = "mgba";
    CHECK(value(app::retroarch_settings(m), "cheevos_enable") == "true");
    CHECK(value(app::core_option_settings(m), "gpsp_serial") == "<none>" && value(app::core_option_settings(m), "mgba_use_bios") == "OFF");
    // Muted and on gpSP: the test pad is allowed (no achievements).
    app::RetroArchSession t = s;
    t.account.reset();
    t.muted = true;
    t.test_pad_port = 50002;
    CHECK(value(app::retroarch_settings(t), "network_remote_enable") == "true");
}

inline void test_gen3_linked_mark() {
    g_test = "gen3 linked mark";
    using app::SaveEdit;
    using gen3_tests::make_flash;
    using app::gen3::Layout;
    app::DataPaths paths{fresh_dir("lib-gen3-linked")};
    std::string err, id;
    std::string fr;
    {
        app::SaveLibrary lib(paths);
        lib.load(&err);
        lib.set_installed({fake_game("pokefirered"), fake_game("pokeleafgreen")});
        fr = lib.cartridge_save("pokefirered");
        CHECK(lib.record(fr) && !lib.record(fr)->linked);
        // A save stored by a session, then marked: kept in library.json.
        const fs::path working = paths.sessions() / "pokefirered-1" / "saves" / "fr.srm";
        CHECK(lib.prepare_working_copy(fr, working, &err));
        write_bytes(working, make_flash(Layout::FireRedLeafGreen, "FIRE", 1, 0, 0, 1));
        CHECK(lib.commit(fr, working, &err));
        CHECK(lib.mark_linked(fr, &err) && lib.record(fr)->linked);
        CHECK(lib.mark_linked(fr, &err)); // again: nothing changes
        CHECK(!lib.mark_linked("nosuchsave", &err));
        // A cart never played (a new save, no file yet) started connected: marked, and its first
        // stored save keeps the mark.
        {
            const app::DataPaths other_paths{fresh_dir("lib-gen3-linked-new")};
            app::SaveLibrary other(other_paths);
            other.load(&err);
            other.set_installed({fake_game("pokeleafgreen")});
            const std::string fresh = other.cartridge_save("pokeleafgreen");
            CHECK(!fresh.empty() && other.record(fresh) && !other.record(fresh)->linked);
            CHECK(other.mark_linked(fresh, &err) && other.record(fresh)->linked);
            const fs::path w = other_paths.sessions() / "pokeleafgreen-1" / "saves" / "lg.srm";
            CHECK(other.prepare_working_copy(fresh, w, &err));
            write_bytes(w, make_flash(Layout::FireRedLeafGreen, "LEAF", 1, 0, 0, 1));
            CHECK(other.commit(fresh, w, &err));
            CHECK(other.record(fresh)->linked);
        }
        // Each Game Boy Advance cart never played: its first save is written on gpSP, the bare
        // 128 KiB flash (131,072 bytes, one whole copy, the rest erased). The library takes it.
        {
            const app::DataPaths p5{fresh_dir("lib-gen3-gpsp-first")};
            app::SaveLibrary five(p5);
            five.load(&err);
            const std::pair<const char*, Layout> games[] = {{"pokeruby", Layout::RubySapphire},
                                                            {"pokesapphire", Layout::RubySapphire},
                                                            {"pokeemerald", Layout::Emerald},
                                                            {"pokefirered", Layout::FireRedLeafGreen},
                                                            {"pokeleafgreen", Layout::FireRedLeafGreen}};
            std::vector<app::InstalledGame> installed;
            for (const auto& [game, layout] : games) installed.push_back(fake_game(game));
            five.set_installed(installed);
            for (const auto& [game, layout] : games) {
                const std::string sid = five.cartridge_save(game);
                const fs::path w = p5.sessions() / (std::string(game) + "-1") / "saves" / "first.srm";
                CHECK(five.prepare_working_copy(sid, w, &err));
                const std::vector<uint8_t> flash = make_flash(layout, "NEW", 0, 5, 0, 1);
                CHECK(flash.size() == 131072u);
                write_bytes(w, flash);
                CHECK(five.mark_linked(sid, &err));
                const bool stored = five.commit(sid, w, &err);
                CHECK(stored);
                if (!stored) std::printf("  %s: %s\n", game, err.c_str());
                std::vector<uint8_t> back, footer;
                CHECK(app::gen3::split(platform::read_bytes(five.canonical_path(sid)), &back, &footer) && back == flash);
                CHECK(app::gen3::detect(back) == layout);
                CHECK(five.record(sid)->linked && !five.record(sid)->last_played.empty());
            }
        }
        // The other cartridge is untouched; a new save starts clean.
        CHECK(!lib.record(lib.cartridge_save("pokeleafgreen"))->linked);
        CHECK(lib.create_save("pokefirered", &id, &err) == SaveEdit::Ok && !lib.record(id)->linked);
        CHECK(lib.swap("pokefirered", fr) == SaveEdit::Ok);
    }
    app::SaveLibrary lib(paths);
    lib.load(&err);
    CHECK(lib.record(fr) && lib.record(fr)->linked); // after a reload
    // A restore from its backups keeps it (the same save).
    CHECK(lib.backup_before_session(fr, &err));
    const auto backups = lib.list_backups(fr);
    CHECK(!backups.empty() && lib.restore_backup(fr, backups.front().path, &err) == SaveEdit::Ok);
    CHECK(lib.record(fr)->linked);
    // A copy set aside from it comes back marked.
    const fs::path working = paths.sessions() / "pokefirered-2" / "saves" / "fr.srm";
    CHECK(lib.prepare_working_copy(fr, working, &err));
    write_bytes(working, make_flash(Layout::FireRedLeafGreen, "FIRE", 2, 0, 0, 2));
    const fs::path q = lib.quarantine(fr, "pokefirered-2", working, &err);
    CHECK(!q.empty() && platform::read_text(q.parent_path() / "INFO.txt").find("linked=1") != std::string::npos);
    CHECK(!q.empty() && lib.recover_quarantined(q.parent_path(), &id, &err) == SaveEdit::Ok);
    CHECK(lib.record(id) && lib.record(id)->linked);
    // Its record gone (another id in its note): the note's mark brings it back marked.
    {
        write_bytes(working, make_flash(Layout::FireRedLeafGreen, "FIRE", 3, 0, 0, 3));
        const fs::path q2 = lib.quarantine(fr, "pokefirered-2", working, &err);
        CHECK(!q2.empty());
        if (!q2.empty()) {
            std::string info = platform::read_text(q2.parent_path() / "INFO.txt");
            info.replace(info.find("save=" + fr), 5 + fr.size(), "save=pokefirered-gone");
            CHECK(platform::write_text_atomic(q2.parent_path() / "INFO.txt", info, &err));
            CHECK(lib.recover_quarantined(q2.parent_path(), &id, &err) == SaveEdit::Ok);
            CHECK(lib.record(id) && lib.record(id)->linked);
        }
    }
    // A deleted save brought back from its backup as a new save is marked too.
    std::string other;
    CHECK(lib.create_save("pokefirered", &other, &err) == SaveEdit::Ok); // fr leaves the cartridge
    fs::path gone;
    CHECK(lib.delete_save(fr, &err, &gone) == SaveEdit::Ok);
    const auto kept = lib.list_backups(fr);
    CHECK(!kept.empty());
    if (!kept.empty()) {
        CHECK(lib.restore_deleted(fr, kept.front().path, &id, &err) == SaveEdit::Ok);
        CHECK(lib.record(id) && lib.record(id)->linked);
    }
    // An import is not marked (whether imported saves start marked is the player's decision).
    CHECK(!lib.record(other)->linked);
}

inline void test_gen3_catch_warnings() {
    g_test = "gen3 catch warnings";
    using namespace app;
    using gen3_tests::make_flash;
    using gen3_tests::sector_at;
    // The owned count: the owned flags of the newest copy's trainer section (0x28, one bit per species).
    for (gen3::Layout l : {gen3::Layout::RubySapphire, gen3::Layout::Emerald, gen3::Layout::FireRedLeafGreen}) {
        auto f = make_flash(l);
        CHECK(gen3::owned_count(f) == 0);
        const size_t at = sector_at(f, 1, 0); // counter 7: copy 1
        auto own = [&](int species) { f[at + 0x28 + (species - 1) / 8] |= (uint8_t)(1 << ((species - 1) % 8)); };
        for (int sp = 1; sp <= 165; sp++) own(sp);
        own(386);
        gen3_tests::seal_sector(f, at, l);
        CHECK(gen3::owned_count(f) == 166);
        // Bits past species 386 (the last byte's spare bits) are not species.
        f[at + 0x28 + 51] |= 0xFC;
        gen3_tests::seal_sector(f, at, l);
        CHECK(gen3::owned_count(f) == 166);
        // The seen flags after them are not counted.
        f[at + 0x5C] = 0xFF;
        gen3_tests::seal_sector(f, at, l);
        CHECK(gen3::owned_count(f) == 166);
        f[at + 0x20] ^= 0x55; // a broken trainer section: no valid save
        CHECK(gen3::owned_count(f) == -1);
    }
    CHECK(gen3::owned_count(std::vector<uint8_t>(gen3::kFlashSize, 0xFF)) == -1);

    // Targets and the games a trade can block.
    CHECK(catch_em_all_target("pokefirered") == 170 && catch_em_all_target("pokeruby") == 177 && catch_em_all_target("pokeemerald") == 212);
    for (const char* id : {"pokesapphire", "pokeleafgreen", "pokered", "pokeblue", "pokeyellow", "pokegold", "pokesilver", "pokecrystal"})
        CHECK(catch_em_all_target(id) == 0);
    for (const char* id : {"pokeblue", "pokesilver", "pokeleafgreen"}) {
        CHECK(trade_blocks_catch_em_all(id));
        CHECK(catch_em_all_warning(id, 0, true) == CatchWarning::TradeBlocks);
        CHECK(catch_em_all_warning(id, -1, true) == CatchWarning::TradeBlocks);
        CHECK(catch_em_all_warning(id, 0, false) == CatchWarning::None); // signed out: nothing
    }
    // Only Blue's set stops as a whole.
    CHECK(trade_locks_achievements("pokeblue"));
    for (const char* id : {"pokered", "pokeyellow", "pokesilver", "pokeleafgreen"}) CHECK(!trade_locks_achievements(id));
    // The games whose "catch it" achievements ask for the save's first.
    for (const char* id : {"pokeyellow", "pokegold", "pokesilver", "pokecrystal"}) CHECK(!first_catch_species(id).empty());
    for (const char* id : {"pokered", "pokeblue", "pokeruby", "pokesapphire", "pokeemerald", "pokefirered", "pokeleafgreen"})
        CHECK(first_catch_species(id).empty());
    // Near the target: from the target minus 5 on.
    struct Near { const char* id; int target; };
    for (const Near n : {Near{"pokefirered", 170}, Near{"pokeruby", 177}, Near{"pokeemerald", 212}}) {
        CHECK(catch_em_all_warning(n.id, n.target - 6, true) == CatchWarning::None);
        CHECK(catch_em_all_warning(n.id, n.target - 5, true) == CatchWarning::NotCounted);
        CHECK(catch_em_all_warning(n.id, n.target, true) == CatchWarning::NotCounted);
        CHECK(catch_em_all_warning(n.id, n.target + 30, true) == CatchWarning::NotCounted);
        CHECK(catch_em_all_warning(n.id, n.target, false) == CatchWarning::None);
        CHECK(catch_em_all_warning(n.id, -1, true) == CatchWarning::NotCounted); // no count: warned, to be safe
        CHECK(catch_em_all_warning(n.id, -1, false) == CatchWarning::None);
    }
    // No warning for the others, whatever the count.
    for (const char* id : {"pokesapphire", "pokered", "pokeyellow", "pokegold", "pokecrystal"}) {
        CHECK(catch_em_all_warning(id, 400, true) == CatchWarning::None);
        CHECK(catch_em_all_warning(id, -1, true) == CatchWarning::None);
    }
    // Who is asked on the Game Boy cable: not a GBA game, not an empty id, not a save told already, once each.
    using G = std::vector<CatchGame>;
    auto names = [](const G& g) {
        std::string s;
        for (const auto& x : g) s += x.game + ":" + x.save + " ";
        return s;
    };
    CHECK(names(catch_questions(G{{"pokeblue", "b1"}, {"pokered", "r1"}}, {})) == "pokeblue:b1 pokered:r1 ");
    CHECK(names(catch_questions(G{{"pokeblue", "b1"}, {"pokered", "r1"}}, {"b1"})) == "pokered:r1 ");
    CHECK(names(catch_questions(G{{"pokeleafgreen", "l1"}, {"pokefirered", "f1"}}, {})).empty());
    CHECK(names(catch_questions(G{{"", "x"}, {"pokesilver", ""}, {"pokesilver", "s1"}, {"pokesilver", "s1"}}, {})) == "pokesilver:s1 ");
}

inline void test_gen3_link_steps() {
    g_test = "gen3 link steps";
    using namespace app;
    LinkSideView run, wait, gone, missed;
    run.on_link = true;
    run.state = NetplayState::Joined;
    gone.gone = true;
    missed.missed = true;
    LinkView fresh;
    fresh.since_yes = 3;
    // Before the cable: both run on gpSP -> the cable; one gone or back on mGBA -> failed.
    LinkSideView up = run;
    up.state = NetplayState::Listening;
    CHECK(gen3_link_step(fresh, up, wait) == LinkStep::Keep);
    CHECK(gen3_link_step(fresh, up, up) == LinkStep::Join);
    CHECK(gen3_link_step(fresh, gone, up) == LinkStep::Failed);
    CHECK(gen3_link_step(fresh, up, gone) == LinkStep::Failed);
    CHECK(gen3_link_step(fresh, up, missed) == LinkStep::Failed);
    // The client could not connect, or the host could not listen: failed at once, no 90 s wait.
    LinkSideView refused = run;
    refused.state = NetplayState::Failed;
    CHECK(gen3_link_step(fresh, up, refused) == LinkStep::Failed);
    CHECK(gen3_link_step(fresh, refused, wait) == LinkStep::Failed);
    LinkSideView quit = run;
    quit.state = NetplayState::Left;
    CHECK(gen3_link_step(fresh, up, quit) == LinkStep::Failed);
    // The wait counts from the host running on gpSP; the outer bound from the yes, whatever happens.
    LinkView late = fresh;
    late.since_host_run = kLinkTalkTimeout - 1;
    CHECK(gen3_link_step(late, up, wait) == LinkStep::Keep);
    late.since_host_run = kLinkTalkTimeout + 1;
    CHECK(gen3_link_step(late, up, wait) == LinkStep::Failed);
    LinkView stuck = fresh;
    stuck.since_yes = kLinkOuterTimeout + 1; // the host never ran: restart_pending() cannot stay true
    CHECK(gen3_link_step(stuck, wait, wait) == LinkStep::Failed);
    // The cable is in: talking once RetroArch says both joined; never talking in time -> failed.
    LinkView in = fresh;
    in.joined = true;
    in.since_host_run = 5;
    CHECK(gen3_link_step(in, up, wait) == LinkStep::Keep);
    CHECK(gen3_link_step(in, run, run) == LinkStep::Talk);
    in.since_host_run = kLinkTalkTimeout + 1;
    CHECK(gen3_link_step(in, up, up) == LinkStep::Failed);
    LinkView talking = in;
    talking.talking = true;
    talking.since_host_run = 500;
    talking.since_yes = 500;
    CHECK(gen3_link_step(talking, run, run) == LinkStep::Keep); // a long session is fine
    // Linked: the host turns off -> the partner leaves too; RetroArch says the other left -> lost.
    CHECK(gen3_link_step(talking, gone, run) == LinkStep::PartnerLeft);
    CHECK(gen3_link_step(talking, run, gone) == LinkStep::PartnerLeft);
    CHECK(gen3_link_step(talking, run, quit) == LinkStep::Lost);
    CHECK(gen3_link_step(talking, quit, run) == LinkStep::Lost);
    CHECK(gen3_link_step(in, run, quit) == LinkStep::Failed); // never talked
    // What the partner does after: back on mGBA, unless the app closes or it turns off anyway.
    CHECK(partner_returns(true, true, false, false) && !partner_returns(true, true, false, true));
}

} // namespace gen3link_tests

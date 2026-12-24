#pragma once
// Achievements made up for the pictures of the README and the site: one small set, given for every
// game by a pretend service on this PC, with badges drawn here pixel by pixel. No real set, badge or
// account is in them.
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Png.hpp"
#include "WindowRun.hpp"
#include "fake_account_server.hpp"

namespace made {

struct Achievement {
    int id; // 1000 x the game's id is added
    const char* title;
    const char* description;
    int points;
    const char* type;
};

inline const std::vector<Achievement>& achievements() {
    static const std::vector<Achievement> list = {
        {1, "Lights Out", "Cross the dark cave without using Flash", 10, ""},
        {2, "Field Notes", "Catch 129 different Pok\\u00e9mon", 25, ""},
        {3, "First of Eight", "Win your first Gym Badge", 5, "progression"},
        {4, "Halfway Up", "Win four Gym Badges", 10, "progression"},
        {5, "All Eight", "Win every Gym Badge", 10, "progression"},
        {6, "Champion", "Enter the Hall of Fame", 25, "win_condition"},
        {7, "Something Moved", "Hatch an Egg", 5, ""},
        {8, "Night Shift", "Catch a Pok\\u00e9mon that only comes out at night", 5, ""},
        {9, "Hook, Line", "Reel in a Pok\\u00e9mon with every rod", 10, ""},
        {10, "Locked Room", "Open the locked room before you leave town", 10, "missable"},
        {11, "Storm Chaser", "Win a battle in a thunderstorm", 5, ""},
        {12, "Gone Green", "Win a Gym battle with Grass types only", 10, ""},
    };
    return list;
}

// The badges, 16 x 16. The ground is each badge's own colour; letters are the inks below.
struct Badge {
    uint32_t ground;
    std::array<const char*, 16> rows;
};

inline const std::array<Badge, 12>& badges() {
    static const std::array<Badge, 12> art = {{
        {0x2A2340, {"................", ".kkk........kkk.", ".kk..........kk.", ".k............k.", "................", "...........yyyy.", ".........yyyyyy.", "..rrr..yyyyyyyy.",
                    "..rrrwwyyyyyyyy.", "..rrrwwyyyyyyyy.", "..rrr..yyyyyyyy.", ".........yyyyyy.", ".k.........yyyy.", ".kk...........k.", ".kkk........kkk.", "................"}},
        {0x2F7FC1, {"................", "................", "..ww........ww..", ".wwwwww..wwwwww.", ".wgggww..wwgggw.", ".wwwwwwwwwwwwww.", ".wggggwwwwggggw.", ".wwwwwwwwwwwwww.",
                    ".wgggwwwwwwgggw.", ".wwwwwwwwwwwwww.", ".wggggwwwwggggw.", ".wwwwwwwwwwwwww.", ".kkkwwwwwwwwkkk.", "....kkkwwkkk....", ".......kk.......", "................"}},
        {0x8C6A4A, {"................", "................", "......gggg......", "....ggwwgggg....", "...gwwwgggggk...", "..ggwwggggggkk..", "..gwggggggggkk..", ".ggggggggkgggkk.",
                    ".gggkggggkkggkk.", ".ggkkkggggggkkk.", ".gggggggggggkkk.", "..gggggkgggkkk..", "..kgggkkkkkkkk..", "....kkkkkkkk....", "................", "................"}},
        {0x3E8E6E, {"................", "..........w.....", ".........www....", ".........wwg....", "........wwggg...", "....w...wgggg...", "...www.kgggggk..", "...wgg.kkggggk..",
                    "..wgggkkggggkkk.", "..ggggkgggggkkk.", ".kggggggggggkkk.", ".kkggggggggkkkk.", ".kkkgggggggkkkk.", "................", "................", "................"}},
        {0xC2453A, {"................", ".......yy.......", ".......yy.......", "......yyyy......", "......yyyy......", ".yyyyyywwyyyyyy.", "..yyyywwyyyyoo..", "...yyywyyyyoo...",
                    "....yyyyyyoo....", "....yyyyyyoo....", "...yyyyyyyyoo...", "...yyyyooyyoo...", "..yyyoo..ooyoo..", "..yoo......oo...", "................", "................"}},
        {0x5B3FA6, {"................", "...yyyyyyyyyy...", ".yyyywyyyyyoyyy.", ".y.yywyyyyyoy.y.", ".y.yywyyyyyoy.y.", ".yyyywyyyyyoyyy.", "...yywyyyyyoy...", "....yyyyyyoo....",
                    ".....yyyyoo.....", "......yyoo......", ".......yo.......", ".......yo.......", ".....yyyyoo.....", "....kkkkkkkk....", "....kkkkkkkk....", "................"}},
        {0x6CB6D9, {"................", "......wwww......", ".....wwwwww.....", "....wwwwwwww....", "....wwgwwwww....", "...wwgggwwwww...", "...wwwgwwwwgw...", "..wwwwwwwwgggw..",
                    "..wwwwwwwwwgww..", "..wwwggwwwwwww..", "..wwggggwwwwww..", "..wwwggwwwgwww..", "...wwwwwwgggw...", "....wwwwwwgw....", "......wwww......", "................"}},
        {0x1E2E5C, {"................", "...w......yyy...", ".........yyy....", "........yyy.....", ".......yyyy.....", "..w....yyyy.....", ".......yyyy.....", ".......yyyyy....",
                    ".......yyyyyy..y", "........yyyyyyyy", "...w.....yyyyyy.", "...........yy...", ".....w..........", "kkkk.......kkkk.", "kkkkkk..kkkkkkkk", "kkkkkkkkkkkkkkkk"}},
        {0x2D8FA8, {"................", "..kk............", "...kk...........", "....kk..........", ".....kkwwwww....", "......kk....w...", ".......kk...w...", "........kk..w...",
                    "............w...", "..ww.....rr.w...", "wwwwww..rrrr....", "......wwrrrrwwww", "...ww...wwww....", ".wwwwww....ww...", "........wwwwwww.", "................"}},
        {0xA7763B, {"................", "................", "...yyyy.........", "..yyyyyy........", ".yyy..yyy.......", ".yy....yy.......", ".yy....yyyyyyyy.", ".yy....yyyyyyyy.",
                    ".yyy..yyy..yo.y.", "..yyyyyy...yo.y.", "...oooo....oo.o.", "................", "................", "................", "................", "................"}},
        {0x4B5668, {"................", "....wwwww.......", "...wwwwwwwww....", ".wwwwwwwwwwwww..", ".wwwwwwwwwwwwww.", ".gggggggggggggg.", "..ggggyyyyggg...", "......yyyy......",
                    ".....yyyy.......", ".b..yyyyyyy..b..", ".b.....yyy...b..", ".b....yyy....b..", "...b..yy..b.....", "...b.yy...b..b..", "...b.y....b..b..", "................"}},
        {0xB7D37A, {"................", "...........eee..", ".......eeeeeee..", ".....eeeeeedee..", "....eeeeeedeee..", "...eeeeeedeeee..", "...eeeeedeeeee..", "..eeedeedeeeee..",
                    "..eeeededeeee...", "..eeeeddeeeee...", "..eeeedeeeee....", "...eedeeeee.....", "...edeeee.......", "..dd............", ".dd.............", "................"}},
    }};
    return art;
}

inline std::array<uint8_t, 3> ink(char c, uint32_t ground) {
    uint32_t v = ground;
    switch (c) {
    case 'k': v = 0x1C1A24; break;
    case 'w': v = 0xFFFFFF; break;
    case 'g': v = 0x9AA3AF; break;
    case 'y': v = 0xFFD65A; break;
    case 'o': v = 0xD99A22; break;
    case 'r': v = 0xD7263D; break;
    case 'b': v = 0x6FB7F2; break;
    case 'e': v = 0x2F8F4E; break;
    case 'd': v = 0x1C5E33; break;
    default: break;
    }
    return {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v};
}

class Service {
public:
    // `md5s`: the made-up dumps, in the catalogue's order.
    Service(std::vector<std::string> md5s, const std::filesystem::path& pictures) : m_md5s(std::move(md5s)), m_server([this](const fake_account::Request& r) { return answer(r); }) {
        std::filesystem::create_directories(pictures);
        for (size_t i = 0; i < badges().size(); i++) {
            const Badge& b = badges()[i];
            std::vector<uint8_t> px(64 * 64 * 4);
            for (int y = 0; y < 64; y++)
                for (int x = 0; x < 64; x++) {
                    const auto c = ink(b.rows[(size_t)y / 4][(size_t)x / 4], b.ground);
                    uint8_t* q = &px[((size_t)y * 64 + (size_t)x) * 4];
                    q[0] = c[2], q[1] = c[1], q[2] = c[0], q[3] = 255;
                }
            const std::filesystem::path file = pictures / (std::to_string(i + 1) + ".png");
            pictures::write_png_bgra(file, px.data(), 64, 64, 64 * 4);
            m_pngs[std::to_string(i + 1)] = text_of(file);
        }
        m_port = m_server.start();
        require(m_port != 0, "the pretend service could not listen on 127.0.0.1");
    }
    std::string url() const { return m_server.url(); }

    // The id of achievement `n` (1-based) of the game at that place of the catalogue (0-based).
    static int id(int game, int n) { return (game + 1) * 1000 + n; }

private:
    // Which of the twelve a game has: the first games more, a few none, so the shelf and the card vary.
    static bool unlocked(int game, int n, bool hardcore) {
        if (game % 7 == 6) return false;
        if (game % 5 == 1 && !hardcore) return true;
        if (game % 5 == 1) return n % 3 != 0;
        const bool got = n == 3 || n == 4 || n == 7 || n == 9 || (game % 3 == 0 && (n == 5 || n == 12));
        return got && (!hardcore || n != 9);
    }

    fake_account::Answer answer(const fake_account::Request& r) const {
        if (r.method == "GET" && r.path.rfind("/Badge/", 0) == 0) {
            const auto it = m_pngs.find(r.path.substr(7, r.path.find(".png") - 7));
            if (it == m_pngs.end()) return {404, "", "text/plain"};
            return {200, it->second, "image/png"};
        }
        if (r.body.rfind("r=achievementsets&", 0) == 0) {
            for (size_t i = 0; i < m_md5s.size(); i++)
                if (r.body.find("&m=" + m_md5s[i]) != std::string::npos) return {200, set_json((int)i)};
            return {404, R"({"Success":false,"Status":404,"Code":"not_found","Error":"Unknown game."})"};
        }
        if (r.body.rfind("r=unlocks&", 0) == 0) {
            const size_t g = r.body.find("&g=");
            const int game = g == std::string::npos ? 0 : std::atoi(r.body.c_str() + g + 3) - 1;
            const bool hardcore = r.body.find("&h=1") != std::string::npos;
            std::string ids;
            for (const Achievement& a : achievements())
                if (unlocked(game, a.id, hardcore)) ids += (ids.empty() ? "" : ",") + std::to_string(id(game, a.id));
            return {200, R"({"Success":true,"GameID":)" + std::to_string(game + 1) + R"(,"HardcoreMode":)" + (hardcore ? "true" : "false") +
                             R"(,"UserUnlocks":[)" + ids + "]}"};
        }
        return {401, R"({"Success":false,"Code":"invalid_credentials","Error":"No."})"};
    }

    std::string set_json(int game) const {
        const std::string g = std::to_string(game + 1);
        std::string out = R"({"Success":true,"GameId":)" + g + R"(,"Title":"Made up","ConsoleId":4,"ImageIconUrl":"","Sets":[{"AchievementSetId":)" + g + R"(,"GameId":)" + g +
                          R"(,"Title":null,"Type":"core","ImageIconUrl":"","Achievements":[)";
        for (const Achievement& a : achievements()) {
            const std::string badge = std::to_string(a.id);
            out += std::string(a.id > 1 ? "," : "") + R"({"ID":)" + std::to_string(id(game, a.id)) + R"(,"MemAddr":"0=1","Title":")" + a.title + R"(","Description":")" +
                   a.description + R"(","Points":)" + std::to_string(a.points) + R"(,"Author":"","Modified":1,"Created":1,"BadgeName":")" + badge +
                   R"(","Flags":3,"Type":)" + (*a.type ? "\"" + std::string(a.type) + "\"" : std::string("null")) + R"(,"Rarity":)" + std::to_string(72 - a.id * 5) +
                   R"(.0,"RarityHardcore":)" + std::to_string(40 - a.id * 3) + R"(.0,"BadgeURL":"http://127.0.0.1:)" + std::to_string(m_port) + "/Badge/" + badge +
                   R"(.png","BadgeLockedURL":""})";
        }
        return out + R"(],"Leaderboards":[]}]})";
    }

    std::vector<std::string> m_md5s;
    std::map<std::string, std::string> m_pngs;
    uint16_t m_port = 0;
    fake_account::Server m_server;
};

} // namespace made

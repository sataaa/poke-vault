#pragma once
// The input lines of the RetroArch configs and the Dolphin pad files, pinned to the exact text the
// config writers gave before the on-screen controls shared their key rules: the default keys, A on K,
// and Q and W given to A and B (keys the Game Boy Advance's shoulders and the Nintendo 64's fixed
// keys would otherwise use).
#include "app/DolphinSession.hpp"
#include "app/InputMap.hpp"
#include "app/RetroArchConfig.hpp"
#include <map>
#include <string>

namespace controls_golden {

inline const std::map<std::string, std::string>& golden_input_text() {
    static const std::map<std::string, std::string> g{
        {"default/ra/gambatte", "input_player1_a=x\ninput_player1_b=z\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l=nul\ninput_player1_r=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"default/ra/mgba", "input_player1_a=x\ninput_player1_b=z\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_l=a\ninput_player1_r=s\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"default/ra/mgba-sgb", "input_player1_a=x\ninput_player1_b=z\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l=nul\ninput_player1_r=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"default/ra/mupen", "input_player1_b=x\ninput_player1_y=z\ninput_player1_l2=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_l_y_minus=w\ninput_player1_l_x_minus=a\ninput_player1_l_y_plus=s\ninput_player1_l_x_plus=d\ninput_player1_l=q\ninput_player1_r=e\ninput_player1_r_y_minus=i\ninput_player1_r_x_minus=j\ninput_player1_r_y_plus=k\ninput_player1_r_x_plus=l\ninput_player1_a=nul\ninput_player1_x=nul\ninput_player1_select=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"default/gcpad/keys", "[GCPad1]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `X`\nButtons/B = `Z`\nButtons/X = `C`\nButtons/Y = `S`\nButtons/Z = `BACK`\nButtons/Start = `RETURN`\nMain Stick/Up = `UP`\nMain Stick/Down = `DOWN`\nMain Stick/Left = `LEFT`\nMain Stick/Right = `RIGHT`\nC-Stick/Up = `I`\nC-Stick/Down = `K`\nC-Stick/Left = `J`\nC-Stick/Right = `L`\nTriggers/L = `Q`\nTriggers/R = `W`\nD-Pad/Up = `T`\nD-Pad/Down = `G`\nD-Pad/Left = `F`\nD-Pad/Right = `H`\n[GCPad2]\nDevice = DInput/0/Keyboard Mouse\n[GCPad3]\nDevice = DInput/0/Keyboard Mouse\n[GCPad4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"default/gcpad/xinput", "[GCPad1]\nDevice = XInput/0/Gamepad\nButtons/A = `Button A` | `DInput/0/Keyboard Mouse:X`\nButtons/B = `Button B` | `DInput/0/Keyboard Mouse:Z`\nButtons/X = `Button X` | `DInput/0/Keyboard Mouse:C`\nButtons/Y = `Button Y` | `DInput/0/Keyboard Mouse:S`\nButtons/Z = `Shoulder R` | `DInput/0/Keyboard Mouse:BACK`\nButtons/Start = `Start` | `DInput/0/Keyboard Mouse:RETURN`\nMain Stick/Up = `Left Y+` | `DInput/0/Keyboard Mouse:UP`\nMain Stick/Down = `Left Y-` | `DInput/0/Keyboard Mouse:DOWN`\nMain Stick/Left = `Left X-` | `DInput/0/Keyboard Mouse:LEFT`\nMain Stick/Right = `Left X+` | `DInput/0/Keyboard Mouse:RIGHT`\nC-Stick/Up = `Right Y+` | `DInput/0/Keyboard Mouse:I`\nC-Stick/Down = `Right Y-` | `DInput/0/Keyboard Mouse:K`\nC-Stick/Left = `Right X-` | `DInput/0/Keyboard Mouse:J`\nC-Stick/Right = `Right X+` | `DInput/0/Keyboard Mouse:L`\nTriggers/L = `Trigger L` | `DInput/0/Keyboard Mouse:Q`\nTriggers/R = `Trigger R` | `DInput/0/Keyboard Mouse:W`\nD-Pad/Up = `Pad N` | `DInput/0/Keyboard Mouse:T`\nD-Pad/Down = `Pad S` | `DInput/0/Keyboard Mouse:G`\nD-Pad/Left = `Pad W` | `DInput/0/Keyboard Mouse:F`\nD-Pad/Right = `Pad E` | `DInput/0/Keyboard Mouse:H`\n[GCPad2]\nDevice = DInput/0/Keyboard Mouse\n[GCPad3]\nDevice = DInput/0/Keyboard Mouse\n[GCPad4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"default/gba", "[GBA1]\nDevice = DInput/0/Keyboard Mouse\n[GBA2]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `M`\nButtons/B = `N`\nButtons/L = `Y`\nButtons/R = `U`\nButtons/SELECT = `O`\nButtons/START = `P`\nD-Pad/Up = `NUMPAD8`\nD-Pad/Down = `NUMPAD5`\nD-Pad/Left = `NUMPAD4`\nD-Pad/Right = `NUMPAD6`\n[GBA3]\nDevice = DInput/0/Keyboard Mouse\n[GBA4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"a-on-k/ra/gambatte", "input_player1_a=k\ninput_player1_b=z\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l=nul\ninput_player1_r=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"a-on-k/ra/mgba", "input_player1_a=k\ninput_player1_b=z\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_l=a\ninput_player1_r=s\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"a-on-k/ra/mgba-sgb", "input_player1_a=k\ninput_player1_b=z\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l=nul\ninput_player1_r=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"a-on-k/ra/mupen", "input_player1_b=k\ninput_player1_y=z\ninput_player1_l2=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_l_y_minus=w\ninput_player1_l_x_minus=a\ninput_player1_l_y_plus=s\ninput_player1_l_x_plus=d\ninput_player1_l=q\ninput_player1_r=e\ninput_player1_r_y_minus=i\ninput_player1_r_x_minus=j\ninput_player1_r_y_plus=nul\ninput_player1_r_x_plus=l\ninput_player1_a=nul\ninput_player1_x=nul\ninput_player1_select=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"a-on-k/gcpad/keys", "[GCPad1]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `K`\nButtons/B = `Z`\nButtons/X = `C`\nButtons/Y = `S`\nButtons/Z = `BACK`\nButtons/Start = `RETURN`\nMain Stick/Up = `UP`\nMain Stick/Down = `DOWN`\nMain Stick/Left = `LEFT`\nMain Stick/Right = `RIGHT`\nC-Stick/Up = `I`\nC-Stick/Left = `J`\nC-Stick/Right = `L`\nTriggers/L = `Q`\nTriggers/R = `W`\nD-Pad/Up = `T`\nD-Pad/Down = `G`\nD-Pad/Left = `F`\nD-Pad/Right = `H`\n[GCPad2]\nDevice = DInput/0/Keyboard Mouse\n[GCPad3]\nDevice = DInput/0/Keyboard Mouse\n[GCPad4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"a-on-k/gcpad/xinput", "[GCPad1]\nDevice = XInput/0/Gamepad\nButtons/A = `Button A` | `DInput/0/Keyboard Mouse:K`\nButtons/B = `Button B` | `DInput/0/Keyboard Mouse:Z`\nButtons/X = `Button X` | `DInput/0/Keyboard Mouse:C`\nButtons/Y = `Button Y` | `DInput/0/Keyboard Mouse:S`\nButtons/Z = `Shoulder R` | `DInput/0/Keyboard Mouse:BACK`\nButtons/Start = `Start` | `DInput/0/Keyboard Mouse:RETURN`\nMain Stick/Up = `Left Y+` | `DInput/0/Keyboard Mouse:UP`\nMain Stick/Down = `Left Y-` | `DInput/0/Keyboard Mouse:DOWN`\nMain Stick/Left = `Left X-` | `DInput/0/Keyboard Mouse:LEFT`\nMain Stick/Right = `Left X+` | `DInput/0/Keyboard Mouse:RIGHT`\nC-Stick/Up = `Right Y+` | `DInput/0/Keyboard Mouse:I`\nC-Stick/Down = `Right Y-`\nC-Stick/Left = `Right X-` | `DInput/0/Keyboard Mouse:J`\nC-Stick/Right = `Right X+` | `DInput/0/Keyboard Mouse:L`\nTriggers/L = `Trigger L` | `DInput/0/Keyboard Mouse:Q`\nTriggers/R = `Trigger R` | `DInput/0/Keyboard Mouse:W`\nD-Pad/Up = `Pad N` | `DInput/0/Keyboard Mouse:T`\nD-Pad/Down = `Pad S` | `DInput/0/Keyboard Mouse:G`\nD-Pad/Left = `Pad W` | `DInput/0/Keyboard Mouse:F`\nD-Pad/Right = `Pad E` | `DInput/0/Keyboard Mouse:H`\n[GCPad2]\nDevice = DInput/0/Keyboard Mouse\n[GCPad3]\nDevice = DInput/0/Keyboard Mouse\n[GCPad4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"a-on-k/gba", "[GBA1]\nDevice = DInput/0/Keyboard Mouse\n[GBA2]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `M`\nButtons/B = `N`\nButtons/L = `Y`\nButtons/R = `U`\nButtons/SELECT = `O`\nButtons/START = `P`\nD-Pad/Up = `NUMPAD8`\nD-Pad/Down = `NUMPAD5`\nD-Pad/Left = `NUMPAD4`\nD-Pad/Right = `NUMPAD6`\n[GBA3]\nDevice = DInput/0/Keyboard Mouse\n[GBA4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"q-w-taken/ra/gambatte", "input_player1_a=q\ninput_player1_b=w\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l=nul\ninput_player1_r=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"q-w-taken/ra/mgba", "input_player1_a=q\ninput_player1_b=w\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_l=a\ninput_player1_r=s\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"q-w-taken/ra/mgba-sgb", "input_player1_a=q\ninput_player1_b=w\ninput_player1_select=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_x=nul\ninput_player1_y=nul\ninput_player1_l=nul\ninput_player1_r=nul\ninput_player1_l2=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"q-w-taken/ra/mupen", "input_player1_b=q\ninput_player1_y=w\ninput_player1_l2=backspace\ninput_player1_start=enter\ninput_player1_right=right\ninput_player1_left=left\ninput_player1_up=up\ninput_player1_down=down\ninput_player1_l_y_minus=nul\ninput_player1_l_x_minus=a\ninput_player1_l_y_plus=s\ninput_player1_l_x_plus=d\ninput_player1_l=nul\ninput_player1_r=e\ninput_player1_r_y_minus=i\ninput_player1_r_x_minus=j\ninput_player1_r_y_plus=k\ninput_player1_r_x_plus=l\ninput_player1_a=nul\ninput_player1_x=nul\ninput_player1_select=nul\ninput_player1_r2=nul\ninput_player1_l3=nul\ninput_player1_r3=nul\n"},
        {"q-w-taken/gcpad/keys", "[GCPad1]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `Q`\nButtons/B = `W`\nButtons/X = `C`\nButtons/Y = `S`\nButtons/Z = `BACK`\nButtons/Start = `RETURN`\nMain Stick/Up = `UP`\nMain Stick/Down = `DOWN`\nMain Stick/Left = `LEFT`\nMain Stick/Right = `RIGHT`\nC-Stick/Up = `I`\nC-Stick/Down = `K`\nC-Stick/Left = `J`\nC-Stick/Right = `L`\nD-Pad/Up = `T`\nD-Pad/Down = `G`\nD-Pad/Left = `F`\nD-Pad/Right = `H`\n[GCPad2]\nDevice = DInput/0/Keyboard Mouse\n[GCPad3]\nDevice = DInput/0/Keyboard Mouse\n[GCPad4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"q-w-taken/gcpad/xinput", "[GCPad1]\nDevice = XInput/0/Gamepad\nButtons/A = `Button A` | `DInput/0/Keyboard Mouse:Q`\nButtons/B = `Button B` | `DInput/0/Keyboard Mouse:W`\nButtons/X = `Button X` | `DInput/0/Keyboard Mouse:C`\nButtons/Y = `Button Y` | `DInput/0/Keyboard Mouse:S`\nButtons/Z = `Shoulder R` | `DInput/0/Keyboard Mouse:BACK`\nButtons/Start = `Start` | `DInput/0/Keyboard Mouse:RETURN`\nMain Stick/Up = `Left Y+` | `DInput/0/Keyboard Mouse:UP`\nMain Stick/Down = `Left Y-` | `DInput/0/Keyboard Mouse:DOWN`\nMain Stick/Left = `Left X-` | `DInput/0/Keyboard Mouse:LEFT`\nMain Stick/Right = `Left X+` | `DInput/0/Keyboard Mouse:RIGHT`\nC-Stick/Up = `Right Y+` | `DInput/0/Keyboard Mouse:I`\nC-Stick/Down = `Right Y-` | `DInput/0/Keyboard Mouse:K`\nC-Stick/Left = `Right X-` | `DInput/0/Keyboard Mouse:J`\nC-Stick/Right = `Right X+` | `DInput/0/Keyboard Mouse:L`\nTriggers/L = `Trigger L`\nTriggers/R = `Trigger R`\nD-Pad/Up = `Pad N` | `DInput/0/Keyboard Mouse:T`\nD-Pad/Down = `Pad S` | `DInput/0/Keyboard Mouse:G`\nD-Pad/Left = `Pad W` | `DInput/0/Keyboard Mouse:F`\nD-Pad/Right = `Pad E` | `DInput/0/Keyboard Mouse:H`\n[GCPad2]\nDevice = DInput/0/Keyboard Mouse\n[GCPad3]\nDevice = DInput/0/Keyboard Mouse\n[GCPad4]\nDevice = DInput/0/Keyboard Mouse\n"},
        {"q-w-taken/gba", "[GBA1]\nDevice = DInput/0/Keyboard Mouse\n[GBA2]\nDevice = DInput/0/Keyboard Mouse\nButtons/A = `M`\nButtons/B = `N`\nButtons/L = `Y`\nButtons/R = `U`\nButtons/SELECT = `O`\nButtons/START = `P`\nD-Pad/Up = `NUMPAD8`\nD-Pad/Down = `NUMPAD5`\nD-Pad/Left = `NUMPAD4`\nD-Pad/Right = `NUMPAD6`\n[GBA3]\nDevice = DInput/0/Keyboard Mouse\n[GBA4]\nDevice = DInput/0/Keyboard Mouse\n"},
    };
    return g;
}

inline void test_input_config_golden() {
    using namespace pv;
    const char* cases[] = {"default", "a-on-k", "q-w-taken"};
    int compared = 0;
    for (int ci = 0; ci < 3; ci++) {
        app::Bindings b = app::default_bindings();
        if (ci == 1) CHECK(app::try_bind_key(b, app::GbButton::A, 'K') == app::BindResult::Ok);
        if (ci == 2) {
            CHECK(app::try_bind_key(b, app::GbButton::A, 'Q') == app::BindResult::Ok);
            CHECK(app::try_bind_key(b, app::GbButton::B, 'W') == app::BindResult::Ok);
        }
        std::array<int, 8> keys{};
        for (size_t i = 0; i < 8; i++) keys[i] = b.key[i] == app::kNoBinding ? 0 : b.key[i];
        auto expect = [&](const std::string& name, const std::string& got) {
            const auto it = golden_input_text().find(std::string(cases[ci]) + "/" + name);
            CHECK(it != golden_input_text().end());
            if (it == golden_input_text().end()) return;
            compared++;
            if (it->second != got) fprintf(stderr, "  %s/%s differs:\n%s\n", cases[ci], name.c_str(), got.c_str());
            CHECK(it->second == got);
        };
        struct Core { const char* name; const char* core; bool sgb; };
        for (const Core& c : {Core{"gambatte", "gambatte", false}, Core{"mgba", "mgba", false}, Core{"mgba-sgb", "mgba", true},
                              Core{"mupen", "mupen64plus_next", false}}) {
            app::RetroArchSession s;
            s.core = c.core;
            s.super_game_boy = c.sgb;
            s.keys = keys;
            std::string out;
            for (const auto& [k, v] : app::retroarch_settings(s))
                // The keys. (That a shared-stage game is given no controller button is in retroarch_tests.)
                if (k.rfind("input_player1_", 0) == 0 && !k.ends_with("_btn") && !k.ends_with("_axis")) out += k + "=" + v + "\n";
            expect(std::string("ra/") + c.name, out);
        }
        app::dolphin::SessionConfig d;
        d.keys = keys;
        expect("gcpad/keys", app::dolphin::gcpad_ini(d));
        d.controller_index = 0;
        expect("gcpad/xinput", app::dolphin::gcpad_ini(d));
        expect("gba", app::dolphin::gba_ini(d));
    }
    CHECK(compared == 21);
}

} // namespace controls_golden

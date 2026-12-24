#include "ControllerArt.hpp"

#include <string>

#include "../platform/Log.hpp"

namespace pv::ui {

namespace {

// {{light}}, {{body}}, {{shade}}, {{deep}} and {{line}} become shades of the theme's controller colour.
const char* const kNintendo64 = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 8 320 206" width="320" height="206">
  <defs>
    <linearGradient id="body" x1="0" y1="36" x2="0" y2="212" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="{{light}}"/><stop offset="0.45" stop-color="{{body}}"/><stop offset="1" stop-color="{{shade}}"/></linearGradient>
    <linearGradient id="trigger" x1="0" y1="14" x2="0" y2="50" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="{{body}}"/><stop offset="1" stop-color="{{deep}}"/></linearGradient>
    <linearGradient id="pad" x1="0" y1="56" x2="0" y2="114" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#4A4650"/><stop offset="1" stop-color="#2C2931"/></linearGradient>
    <radialGradient id="stick" cx="156" cy="133" r="19" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#E3E6EA"/><stop offset="1" stop-color="#969CA6"/></radialGradient>
  </defs>
  <!-- L and R, behind the body -->
  <path d="M34 62 C36 36 52 20 78 18 C98 17 112 24 116 44 Z" fill="url(#trigger)" stroke="{{line}}" stroke-width="1.5"/>
  <path d="M286 62 C284 36 268 20 242 18 C222 17 208 24 204 44 Z" fill="url(#trigger)" stroke="{{line}}" stroke-width="1.5"/>
  <!-- the body: one piece, its three grips growing out of it -->
  <path id="shell" d="M160 41 C184 41 206 36 230 37 C274 39 304 64 308 102 C311 130 305 158 299 182 C295 199 286 208 273 208 C260 208 252 199 248 184 C244 167 240 152 226 149 C211 146 200 153 194 168 C189 181 187 190 183 199 C179 208 171 212 160 212 C149 212 141 208 137 199 C133 190 131 181 126 168 C120 153 109 146 94 149 C80 152 76 167 72 184 C68 199 60 208 47 208 C34 208 25 199 21 182 C15 158 9 130 12 102 C16 64 46 39 90 37 C114 36 136 41 160 41 Z" fill="url(#body)" stroke="{{line}}" stroke-width="2"/>
  <!-- light along the top edge -->
  <path d="M19 92 C27 62 54 45 91 43.5 C115 42.5 136 47 160 47 C184 47 205 42.5 229 43.5 C266 45 293 62 301 92" fill="none" stroke="#FFFFFF" stroke-opacity="0.22" stroke-width="2.5" stroke-linecap="round"/>
  <!-- the raised middle, down into its grip -->
  <path d="M130 62 C140 56 180 56 190 62 C197 84 194 120 189 146 C185 166 181 180 178 191 C174 201 146 201 142 191 C139 180 135 166 131 146 C126 120 123 84 130 62 Z" fill="#FFFFFF" fill-opacity="0.06"/>
  <!-- finger rests of the outer grips -->
  <path d="M27 150 C31 170 34 184 40 194" fill="none" stroke="#FFFFFF" stroke-opacity="0.13" stroke-width="4" stroke-linecap="round"/>
  <path d="M293 150 C289 170 286 184 280 194" fill="none" stroke="#000000" stroke-opacity="0.14" stroke-width="4" stroke-linecap="round"/>
  <!-- D-pad in its dish -->
  <circle cx="70" cy="90" r="34" fill="#000000" fill-opacity="0.13"/>
  <path d="M63 64 H77 Q80 64 80 67 V80 H93 Q96 80 96 83 V97 Q96 100 93 100 H80 V113 Q80 116 77 116 H63 Q60 116 60 113 V100 H47 Q44 100 44 97 V83 Q44 80 47 80 H60 V67 Q60 64 63 64 Z" fill="url(#pad)" stroke="#1E1B22" stroke-width="1.5"/>
  <path d="M70 68 L74 74 H66 Z M70 112 L66 106 H74 Z M48 90 L54 86 V94 Z M92 90 L86 94 V86 Z" fill="#FFFFFF" fill-opacity="0.28"/>
  <circle cx="70" cy="90" r="6" fill="#000000" fill-opacity="0.22"/>
  <!-- Start -->
  <circle cx="160" cy="80" r="10.5" fill="#000000" fill-opacity="0.25"/>
  <circle cx="160" cy="79" r="9" fill="#D7263D"/><path d="M153.5 76 A7 7 0 0 1 166.5 76" fill="none" stroke="#FFFFFF" stroke-opacity="0.45" stroke-width="1.8" stroke-linecap="round"/>
  <!-- the stick in its eight-sided gate -->
  <path d="M151 114 H169 L183 128 V146 L169 160 H151 L137 146 V128 Z" fill="#2B2830" stroke="#1E1B22" stroke-width="1.5" stroke-linejoin="round"/>
  <circle cx="160" cy="137" r="15.5" fill="url(#stick)" stroke="#7C828C" stroke-width="1"/>
  <circle cx="160" cy="137" r="10.5" fill="none" stroke="#7C828C" stroke-opacity="0.7" stroke-width="1.3"/>
  <circle cx="160" cy="137" r="6" fill="none" stroke="#7C828C" stroke-opacity="0.7" stroke-width="1.3"/>
  <!-- Z, the trigger under the middle grip -->
  <path d="M145 184 H175 Q178 184 177 188 L175 196 Q174 199 170 199 H150 Q146 199 145 196 L143 188 Q142 184 145 184 Z" fill="#2B2830" fill-opacity="0.75"/>
  <!-- B and A, C -->
  <g fill="#000000" fill-opacity="0.22"><circle cx="208" cy="99.5" r="13.5"/><circle cx="233" cy="126.5" r="13.5"/><circle cx="257" cy="59.5" r="10"/><circle cx="257" cy="104.5" r="10"/><circle cx="234.5" cy="82" r="10"/><circle cx="279.5" cy="82" r="10"/></g>
  <circle cx="208" cy="98" r="12" fill="#1FA36B"/><circle cx="233" cy="125" r="12" fill="#2952CC"/>
  <g fill="#F2C230"><circle cx="257" cy="58" r="8.8"/><circle cx="257" cy="103" r="8.8"/><circle cx="234.5" cy="80.5" r="8.8"/><circle cx="279.5" cy="80.5" r="8.8"/></g>
  <g fill="none" stroke="#FFFFFF" stroke-opacity="0.45" stroke-width="1.8" stroke-linecap="round"><path d="M199 94 A10 10 0 0 1 217 94"/><path d="M224 121 A10 10 0 0 1 242 121"/><path d="M250.5 55 A7 7 0 0 1 263.5 55"/><path d="M250.5 100 A7 7 0 0 1 263.5 100"/><path d="M228 77.5 A7 7 0 0 1 241 77.5"/><path d="M273 77.5 A7 7 0 0 1 286 77.5"/></g>
  <path d="M257 53.5 L261 60.5 H253 Z M257 107.5 L253 100.5 H261 Z M230 80.5 L237 76.5 V84.5 Z M284 80.5 L277 84.5 V76.5 Z" fill="#6B5310"/>
</svg>)svg";

const char* const kGameCube = R"svg(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 8 320 206" width="320" height="206">
  <defs>
    <linearGradient id="body" x1="0" y1="38" x2="0" y2="208" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="{{light}}"/><stop offset="0.45" stop-color="{{body}}"/><stop offset="1" stop-color="{{shade}}"/></linearGradient>
    <linearGradient id="trigger" x1="0" y1="18" x2="0" y2="56" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#B9BEC8"/><stop offset="1" stop-color="#7F8591"/></linearGradient>
    <linearGradient id="z" x1="0" y1="34" x2="0" y2="52" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#8268EA"/><stop offset="1" stop-color="#5338B8"/></linearGradient>
    <linearGradient id="pad" x1="0" y1="124" x2="0" y2="168" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#C3C8D1"/><stop offset="1" stop-color="#8D939E"/></linearGradient>
    <radialGradient id="stick" cx="72" cy="82" r="21" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#E3E6EA"/><stop offset="1" stop-color="#969CA6"/></radialGradient>
    <radialGradient id="cstick" cx="204" cy="142" r="15" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#FFD95A"/><stop offset="1" stop-color="#DDA51A"/></radialGradient>
    <radialGradient id="a" cx="238" cy="86" r="26" gradientUnits="userSpaceOnUse"><stop offset="0" stop-color="#35C688"/><stop offset="1" stop-color="#178556"/></radialGradient>
  </defs>
  <!-- L, R and Z, behind the body -->
  <path d="M28 74 C30 44 44 25 68 21 C92 17 114 26 122 50 Z" fill="url(#trigger)" stroke="{{line}}" stroke-width="1.5"/>
  <path d="M292 74 C290 44 276 25 252 21 C228 17 206 26 198 50 Z" fill="url(#trigger)" stroke="{{line}}" stroke-width="1.5"/>
  <path d="M196 56 C198 43 208 36 224 35 C250 33 273 40 284 62 Z" fill="url(#z)" stroke="{{line}}" stroke-width="1.5"/>
  <!-- the body: one piece, round wings running out into the two grips -->
  <path d="M160 58 C178 58 190 46 222 45 C268 44 298 66 304 104 C308 130 308 160 303 184 C300 199 291 207 280 206 C267 205 261 196 256 185 C252 175 247 170 240 172 C230 175 224 183 208 183 C190 183 178 172 172 160 C168 152 152 152 148 160 C142 172 130 183 112 183 C96 183 90 175 80 172 C73 170 68 175 64 185 C59 196 53 205 40 206 C29 207 20 199 17 184 C12 160 12 130 16 104 C22 66 52 44 98 45 C130 46 142 58 160 58 Z" fill="url(#body)" stroke="{{line}}" stroke-width="2"/>
  <path d="M23 96 C32 67 60 51 98 51.5 C129 52 141 64 160 64 C179 64 191 52 222 51.5 C260 51 288 67 297 96" fill="none" stroke="#FFFFFF" stroke-opacity="0.22" stroke-width="2.5" stroke-linecap="round"/>
  <path d="M22 150 C23 170 25 184 32 194" fill="none" stroke="#FFFFFF" stroke-opacity="0.13" stroke-width="4" stroke-linecap="round"/>
  <path d="M298 150 C297 170 295 184 288 194" fill="none" stroke="#000000" stroke-opacity="0.14" stroke-width="4" stroke-linecap="round"/>
  <!-- the dishes the controls sit in -->
  <circle cx="76" cy="88" r="33" fill="#000000" fill-opacity="0.10"/>
  <circle cx="244" cy="92" r="42" fill="#FFFFFF" fill-opacity="0.05"/>
  <circle cx="112" cy="146" r="29" fill="#000000" fill-opacity="0.10"/>
  <circle cx="208" cy="146" r="29" fill="#000000" fill-opacity="0.10"/>
  <!-- the stick in its eight-sided gate -->
  <path d="M66.5 65 H85.5 L99 78.5 V97.5 L85.5 111 H66.5 L53 97.5 V78.5 Z" fill="#2B2830" stroke="#1E1B22" stroke-width="1.5" stroke-linejoin="round"/>
  <circle cx="76" cy="88" r="17" fill="url(#stick)" stroke="#7C828C" stroke-width="1"/>
  <circle cx="76" cy="88" r="12" fill="none" stroke="#7C828C" stroke-opacity="0.7" stroke-width="1.3"/>
  <circle cx="76" cy="88" r="7" fill="none" stroke="#7C828C" stroke-opacity="0.7" stroke-width="1.3"/>
  <!-- D-pad -->
  <path d="M106.5 126 H117.5 Q120 126 120 128.5 V138 H129.5 Q132 138 132 140.5 V151.5 Q132 154 129.5 154 H120 V163.5 Q120 166 117.5 166 H106.5 Q104 166 104 163.5 V154 H94.5 Q92 154 92 151.5 V140.5 Q92 138 94.5 138 H104 V128.5 Q104 126 106.5 126 Z" fill="url(#pad)" stroke="#5E636D" stroke-width="1.3"/>
  <path d="M112 129.5 L115 134 H109 Z M112 162.5 L109 158 H115 Z M95.5 146 L100 143 V149 Z M128.5 146 L124 149 V143 Z" fill="#000000" fill-opacity="0.28"/>
  <circle cx="112" cy="146" r="4.5" fill="#000000" fill-opacity="0.12"/>
  <!-- the C stick -->
  <path d="M201 129 H215 L225 139 V153 L215 163 H201 L191 153 V139 Z" fill="#2B2830" stroke="#1E1B22" stroke-width="1.5" stroke-linejoin="round"/>
  <circle cx="208" cy="146" r="12" fill="url(#cstick)" stroke="#A87C10" stroke-width="1"/>
  <!-- Start -->
  <circle cx="160" cy="93.5" r="8.5" fill="#000000" fill-opacity="0.25"/><circle cx="160" cy="92" r="7" fill="#C3C8D1"/>
  <!-- A, with B, X and Y around it -->
  <g fill="none" stroke="#000000" stroke-opacity="0.22" stroke-linecap="round" stroke-width="17"><path d="M271.5 81 A29.5 29.5 0 0 1 271.5 106"/><path d="M229 67.5 A29.5 29.5 0 0 1 254 65"/></g>
  <g fill="none" stroke="#C9CED6" stroke-linecap="round" stroke-width="14"><path d="M271.5 80 A29.5 29.5 0 0 1 271.5 105"/><path d="M229 66 A29.5 29.5 0 0 1 254 63.5"/></g>
  <circle cx="244" cy="94" r="20" fill="#000000" fill-opacity="0.22"/><circle cx="244" cy="92" r="18.5" fill="url(#a)"/>
  <path d="M230 85.5 A15.5 15.5 0 0 1 258 85.5" fill="none" stroke="#FFFFFF" stroke-opacity="0.4" stroke-width="2" stroke-linecap="round"/>
  <circle cx="213" cy="113" r="11.5" fill="#000000" fill-opacity="0.22"/><circle cx="213" cy="111.5" r="10" fill="#D7263D"/>
  <path d="M206 108 A8 8 0 0 1 220 108" fill="none" stroke="#FFFFFF" stroke-opacity="0.45" stroke-width="1.8" stroke-linecap="round"/>
</svg>)svg";

std::string tinted(std::string svg, const ColorF& body) {
    auto put = [&](const std::string& name, const ColorF& c) {
        const Color rgb{c};
        const std::string hex = U"#{:0>2X}{:0>2X}{:0>2X}"_fmt(rgb.r, rgb.g, rgb.b).narrow();
        for (size_t at = svg.find(name); at != std::string::npos; at = svg.find(name, at + hex.size())) svg.replace(at, name.size(), hex);
    };
    const ColorF black{0, 0, 0}, white{1, 1, 1};
    put("{{light}}", body.lerp(white, 0.16));
    put("{{body}}", body);
    put("{{shade}}", body.lerp(black, 0.16));
    put("{{deep}}", body.lerp(black, 0.35));
    put("{{line}}", body.lerp(black, 0.45));
    return svg;
}

struct Drawn {
    int width = 0;
    Color body{0, 0, 0, 0};
    Texture picture;
};

} // namespace

const Texture& controller_art(bool gamecube, const ColorF& body, int width) {
    static Drawn drawn[2];
    Drawn& d = drawn[gamecube ? 1 : 0];
    const Color colour{body};
    if (width > 0 && (d.width != width || d.body != colour)) {
        const int height = (int)std::ceil(width * kControllerArtH / kControllerArtW);
        const SVG svg = SVG::Parse(tinted(gamecube ? kGameCube : kNintendo64, body));
        d.picture = svg ? Texture{svg.render(width, height)} : Texture{};
        d.width = width;
        d.body = colour;
        if (!d.picture) PV_LOG("the %s controller could not be drawn at %d px", gamecube ? "GameCube" : "Nintendo 64", width);
    }
    return d.picture;
}

// The curves are the drawings' own (their paths above), followed between two of their points.
Array<Vec2> controller_part(bool gamecube, ControllerPart part) {
    Array<Vec2> out;
    auto along = [&](const Bezier3& b, double from, double to) {
        for (int i = 0; i <= 12; i++) out << b.getPos(from + (to - from) * i / 12);
    };
    if (part == ControllerPart::Dpad) {
        const Vec2 c = gamecube ? Vec2{112, 146} : Vec2{70, 90};
        const double reach = gamecube ? 20 : 26, half = gamecube ? 8 : 10;
        for (const Vec2 p : {Vec2{-half, -reach}, Vec2{half, -reach}, Vec2{half, -half}, Vec2{reach, -half}, Vec2{reach, half}, Vec2{half, half},
                             Vec2{half, reach}, Vec2{-half, reach}, Vec2{-half, half}, Vec2{-reach, half}, Vec2{-reach, -half}, Vec2{-half, -half}})
            out << c + p;
        return out;
    }
    if (!gamecube) { // the left one: its dome, then back along the body's edge
        along({Vec2{34, 62}, Vec2{36, 36}, Vec2{52, 20}, Vec2{78, 18}}, 0.1, 1);
        along({Vec2{78, 18}, Vec2{98, 17}, Vec2{112, 24}, Vec2{116, 44}}, 0.05, 0.85);
        along({Vec2{90, 37}, Vec2{46, 39}, Vec2{16, 64}, Vec2{12, 102}}, 0, 0.45);
    } else if (part == ControllerPart::Z) { // the right side as the left one's mirror picture
        along({Vec2{36, 62}, Vec2{47, 40}, Vec2{70, 33}, Vec2{96, 35}}, 0.1, 1);
        along({Vec2{96, 35}, Vec2{112, 36}, Vec2{122, 43}, Vec2{124, 56}}, 0.05, 0.6);
        along({Vec2{98, 45}, Vec2{52, 44}, Vec2{22, 66}, Vec2{16, 104}}, 0, 0.5);
    } else {
        along({Vec2{28, 74}, Vec2{30, 44}, Vec2{44, 25}, Vec2{68, 21}}, 0.1, 1);
        along({Vec2{68, 21}, Vec2{92, 17}, Vec2{114, 26}, Vec2{122, 50}}, 0.05, part == ControllerPart::R ? 0.75 : 0.9);
        if (part == ControllerPart::R) {
            along({Vec2{96, 35}, Vec2{70, 33}, Vec2{47, 40}, Vec2{36, 62}}, 0, 0.95);
        } else {
            along({Vec2{98, 45}, Vec2{52, 44}, Vec2{22, 66}, Vec2{16, 104}}, 0, 0.62);
        }
    }
    if (part != ControllerPart::L) {
        for (Vec2& p : out) p.x = kControllerArtW - p.x;
        out.reverse();
    }
    return out;
}

} // namespace pv::ui

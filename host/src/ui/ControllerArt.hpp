#pragma once
#include <Siv3D.hpp>

namespace pv::ui {

// The controller of a game on the TV, drawn here: one body with its grips, in the theme's colour.
// Its units: 320 wide, 206 high. The letters, the key caps and the lights are HostControls.cpp's.
inline constexpr double kControllerArtW = 320, kControllerArtH = 206;

// The picture `width` pixels wide, drawn again when its size or colour changes; empty if that failed.
const Texture& controller_art(bool gamecube, const ColorF& body, int width);

// The shape of a part that no circle or bar fits, for its light, in the drawing's units: what shows of
// a trigger above the body (of the GameCube's R above Z), and the D-pad's cross.
enum class ControllerPart { L, R, Z, Dpad };
Array<Vec2> controller_part(bool gamecube, ControllerPart part);

} // namespace pv::ui

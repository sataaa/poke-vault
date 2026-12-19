// The colour roles of a theme, in the one order everything uses: theme.json's "colours" keys, the
// Theme members the widgets draw with, and the Poké Ball colours compiled in as the default.
// X(json key, Theme member, 0xRRGGBBAA)
#pragma once

#define PV_THEME_ROLES(X) \
    X(bg, bg, 0xF1ECEEFFu) \
    X(texture, texture, 0x8C28500Du) \
    X(surface, surface, 0xFFFFFFFFu) \
    X(surfaceAlt, surface_alt, 0xFFF2F5FFu) \
    X(ink, ink, 0x3A2A31FFu) \
    X(inkMuted, ink_muted, 0x776670FFu) \
    X(accent, accent, 0xE3101EFFu) \
    X(accentInk, accent_ink, 0xFFFFFFFFu) \
    X(accentText, accent_text, 0xCC0F1CFFu) \
    X(band, band, 0x2B1F26FFu) \
    X(bandInk, band_ink, 0xFFF4F7FFu) \
    X(bandMuted, band_muted, 0xCDBFC6FFu) \
    X(bandTexture, band_texture, 0xFFFFFF09u) \
    X(hBar, h_bar, 0x00000000u) \
    X(bandHover, band_hover, 0xFFFFFF1Fu) \
    X(bandPress, band_press, 0x00000033u) \
    X(focus, focus, 0xFFB300FFu) \
    X(focusEdge, focus_edge, 0xB87D00FFu) \
    X(glow, glow, 0xFFB3008Cu) \
    X(success, success, 0x2FB06EFFu) \
    X(successText, success_text, 0x17774AFFu) \
    X(warning, warning, 0xFF9F1AFFu) \
    X(warningText, warning_text, 0xA65B00FFu) \
    X(danger, danger, 0xC81E40FFu) \
    X(dangerFill, danger_fill, 0xC81E40FFu) \
    X(dangerInk, danger_ink, 0xFFFFFFFFu) \
    X(tabOnBg, tab_on_bg, 0xFFFFFFFFu) \
    X(tabOnInk, tab_on_ink, 0x3A2A31FFu) \
    X(tabUnderline, tab_underline, 0xE3101EFFu) \
    X(toastBg, toast_bg, 0x2B1F26FFu) \
    X(toastInk, toast_ink, 0xFFF4F7FFu) \
    X(toastMuted, toast_muted, 0xCDBFC6FFu) \
    X(toastLink, toast_link, 0xA897FFFFu) \
    X(shell, shell, 0xFFFFFFFFu) \
    X(shellEdge, shell_edge, 0x3A2A312Eu) \
    X(screenOff, screen_off, 0xC9D6B8FFu) \
    X(shadow, shadow, 0x5A1E321Au) \
    X(scrim, scrim, 0x2B1F2673u) \
    X(modalShadow, modal_shadow, 0x2B1F2659u) \
    X(medalSilver, medal_silver, 0xB8BEC8FFu) \
    X(medalSilverEdge, medal_silver_edge, 0x8A909BFFu) \
    X(medalGold, medal_gold, 0xE0A526FFu) \
    X(medalGoldEdge, medal_gold_edge, 0x9C6F0EFFu) \
    X(badgeCase, badge_case, 0x2B1F26FFu) \
    X(cartGb, cart_gb, 0xE4DDE1FFu) \
    X(cartGba, cart_gba, 0x8C8794FFu) \
    X(gbaShell, gba_shell, 0x5A4FA8FFu) \
    X(cartN64, cart_n64, 0x5B5360FFu) \
    X(console, console, 0x4A4450FFu) \
    X(controller, controller, 0x5B5360FFu) \
    X(tvBody, tv_body, 0x3A2A31FFu) \
    X(tvScreen, tv_screen, 0x1E2440FFu) \
    X(lens, lens, 0x2B1F26FFu) \
    X(powerLed, power_led, 0x2FB06EFFu) \
    X(dexBody, dex_body, 0xE3101EFFu) \
    X(dexLens, dex_lens, 0x3D7BFFFFu) \
    X(dpad, dpad, 0x3A2A31FFu) \
    X(startSelect, start_select, 0x776670FFu) \
    X(linkPort, link_port, 0x776670FFu) \
    X(linkCable, link_cable, 0x6E56CFFFu) \
    X(subsetTag, subset_tag, 0xE5B000FFu) \
    X(subsetTagInk, subset_tag_ink, 0x1A1A1AFFu)

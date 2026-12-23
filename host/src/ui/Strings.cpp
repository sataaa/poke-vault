#include "Strings.hpp"

#include "../app/PlayedLine.hpp"
#include "../platform/Fs.hpp"

#include <array>
#include <iterator>
#include <vector>

namespace pv::ui {

namespace {

// Order must match enum class Str; the static_assert below checks the count.
constexpr const char32_t* kEnglish[] = {
    U"Poke Vault",
    U"Library",
    U"Saves",
    U"Settings",
    // Onboarding
    U"Set up your vault",
    U"Welcome! What should we call you?",
    U"This is your Poke Vault name. It labels your vault and your saves.",
    U"Your trainer names inside each game stay the same.",
    U"Profile name",
    U"You can change it later in Settings.",
    U"Next ▶",
    U"Please type a name first.",
    U"That name is a little long. 12 characters at most.",
    // Shelf
    U"Your games",
    U"1 on the shelf",
    U"{} on the shelf",
    U"New save · starts a new game",
    U"Last played {}",
    U"Not played here yet", // DetailNeverPlayed: an imported save was played, just not here
    U"Last played today {}", // DetailPlayedToday
    U"Last played yesterday {}", // DetailPlayedYesterday
    U"Manage save",
    U"▶ Play",
    U"Library",
    U"No games yet",
    U"Poke Vault plays the Pokémon games from your own ROM dumps. Show it the folder where you keep them, "
    U"and its games will be waiting right here!",
    U"Your games are read from a folder of your own ROM dumps",
    U"Nothing is copied: your files stay where they are.",
    U"No supported games were found in {}.",
    U"Your saves will live here too, one for each game.",
    U"Pokédex",
    // Running
    U"Games",
    U"PLAYING",
    U"Booting…",
    U"Saving… one moment",
    U"Saving your games…",
    U"Turn off",
    U"Any controller", // AnyController: no controller chosen, so any one plays the focused game
    U"▶ Start on its own",
    U"Keep playing",
    U"▶ Start",
    U"{0} runs on its own: the Game Boys are turned off first.",
    U"Turn off {0} and start",
    U"Another game is about to start.",
    U"Up to 4 games at once. Turn one off first.",
    U"⇄ Start connected to {}",
    U"Connect link cable",
    U"Unplug link cable",
    U"Link cable connected",
    U"Link cable unplugged",
    U"{0} ⇄ {1}",
    U"{} already has a link cable. Unplug it first.",
    U"{} cannot use the link cable yet.",
    U"{} is turning off.",
    U"The link cable could not be connected.",
    U"Waiting for {}…",
    // Dialogs
    U"Saving",
    U"Still saving",
    U"The game is still writing its save. If you turn it off now, the save in progress may be lost.",
    U"Keep waiting",
    U"Turn off anyway",
    U"Start {0}?",
    U"Your Game Boy will be turned off.",
    U"Both Game Boys will be turned off.",
    U"All Game Boys will be turned off.",
    U"Anything you have not saved inside {0} will be lost.",
    U"Anything you have not saved inside {0} or {1} will be lost.",
    U"Anything you have not saved inside them will be lost.",
    U"Turn off and continue",
    U"Something went wrong",
    U"{} couldn't start",
    U"The game didn't get going this time. Your save is safe. You can try again, and the details below may help.",
    U"The game couldn't find or read its ROM. Check that the dump is still in your ROMs folder, then try again.",
    U"{} stopped unexpectedly",
    U"The game stopped on its own. Your last committed save is safe; anything from this session was set aside, "
    U"just in case.",
    U"{} was turned off",
    U"The game didn't close in time, so Poke Vault turned it off. Anything from this session was set aside, just "
    U"in case.",
    U"Details",
    U"Hide details",
    U"Copy",
    U"Copied!",
    U"OK",
    // Settings
    U"Settings",
    U"General",
    U"Controls",
    U"Profile name",
    U"Theme",
    U"UI sounds",
    U"Animations",
    U"App volume",
    U"Saves folder",
    U"Controller",
    U"No controllers found. Plug one in any time.",
    U"Buttons",
    U"Button",
    U"Keyboard",
    U"Controller",
    U"Press a key…",
    U"Press a button…",
    U"Reset to defaults",
    U"Saved",
    U"F1–F4, F11 and Esc are kept for Poke Vault. Please pick another key.",
    U"That one is already used for {}.",
    U"That key can't be used. Please pick another one.",
    U"Choose a controller above first.",
    U"On",
    U"Off",
    U"Click to edit · Enter to save",
    // Added
    U"{} unfinished save(s) from last time were set aside.",
    U"Xbox-style controller {}",
    U"Gamepad {}",
    U"The game",
    U"Poke Vault couldn't store the save from this session. It was set aside, so nothing is lost; the details below say why.",
    U"D-pad / stick",
    U"A",
    U"B",
    U"Select",
    U"Start",
    U"Right",
    U"Left",
    U"Up",
    U"Down",
    U"Backspace",
    U"Tab",
    U"Enter",
    U"Shift",
    U"Ctrl",
    U"Alt",
    U"Caps Lock",
    U"Esc",
    U"Space",
    U"Page Up",
    U"Page Down",
    U"End",
    U"Home",
    U"Insert",
    U"Delete",
    U"Left Shift",
    U"Right Shift",
    U"Left Ctrl",
    U"Right Ctrl",
    U"Left Alt",
    U"Right Alt",
    U"Num {}",
    U"D-pad {}",
    U"Menu",
    U"View",
    U"L stick",
    U"R stick",
    U"Button {}",
    U"Could not create the connection to the game: {}",
    U"The ROM was not found at {}. Check that it is still in your ROMs folder.",
    U"The save '{}' is already in use by another game.",
    U"Could not prepare the save: {}",
    U"The save list could not be written, so the game was not started. Your save is untouched. "
    U"Check that the data folder can be written to, then try again: {}",
    U"The save '{}' is still waiting to finish storing from an earlier game. Restart Poke Vault to finish it, then play again.",
    U"These saves were left half stored. They finish storing the next time Poke Vault starts: restart it before playing them again.",
    U"The game could not be started: {}",
    U"The game did not connect: {}",
    U"The game stopped unexpectedly.",
    U"The game stopped responding (no sign of life for 10 seconds).",
    U"The game showed no picture within 15 seconds.",
    U"The game did not close by itself after saving.",
    U"Exit code {}",
    U"Could not store the save: {}",
    U"Game log: {}",
    U"The save from this session was set aside at {}.",
    U"The save from this session could not be set aside ({}). It is still in the session folder.",
    U"clean exit",
    U"fatal error",
    U"bad command line",
    U"host connection lost",
    U"a DLL is missing next to the game",
    U"access violation",
    U"Licences",
    U"Please enter a saves folder.",
    U"Please enter a full path, such as D:\\Saves.",
    U"Turn the game off before moving your saves.",
    U"Saves",
    U"Your saves have moved",
    U"Moved {} save(s) to {}.",
    U"New saves will be kept in {}.",
    U"Some save files were already in that folder. They were renamed so nothing is lost:\n{}",
    U"Your saves are already in that folder.",
    U"Your saves were not moved",
    U"Your saves are still in {}. The details: {}",
    U"Your saves are all still in {}.\nNot everything in {} could be put back as it was:\n{}",
    U"{1} is now named {0}",
    U"{} is a copy of your save",
    U"and {} more, listed in the log",
    U"{} old file(s) could not be deleted from {}. You don't need them there anymore.",
    U"Key {}",
    // Saves tab
    U"Games",
    U"Saves",
    U"1 save",
    U"{} saves",
    U"＋ New save",
    U"Import .sav",
    U"Export .sav",
    U"Put in cartridge",
    U"Backups",
    U"Delete",
    U"In cartridge",
    U"In use",
    U"In a running game. Turn it off to change this save.",
    U"New save",
    U"Unreadable save",
    U"Saved game", // SvPlainName: a save of a game the app reads nothing from
    U"{} KiB saved", // SvPlainKiB
    U"{} bytes saved", // SvPlainBytes
    U"Starts a new game",
    U"{}h {}m", // SvPlayTime
    U"{}m", // SvPlayTimeMinutes
    U"1 badge",
    U"{} badges",
    U"1 medal", // SvMedalsOne: the Trading Card Game's
    U"{} medals", // SvMedalsMany
    U"1 card", // SvCardsOne: the cards of the Trading Card Game's album
    U"{} cards", // SvCardsMany
    U"From {}",
    U"Set-aside copies",
    U"Set aside {} when a game stopped unexpectedly",
    U"Keep as a new save",
    U"Deleted saves",
    U"Deleted {} · 1 backup",
    U"Deleted {} · {} backups",
    U"No games yet. Choose your ROMs folder in the Library, and their saves will show up here.",
    U"Game Boy save",
    U"All files",
    U"Import a save into {}",
    U"Export {}",
    U"Backups",
    U"A backup is made each time you play. The last 10 are kept, newest first.",
    U"No backups yet. One is made each time you play.",
    U"This save is in a running game. Turn it off to restore a backup.",
    U"Restore",
    U"Restore as a new save",
    U"Close",
    U"Cancel",
    U"Delete save",
    U"Delete {}?",
    U"It leaves this list. Its backups stay, so you can bring it back from Deleted saves.",
    U"{} is in the cartridge now.",
    U"A new save is in the cartridge. Press Play to start a new game.",
    U"{} is in the cartridge now.",
    U"Exported to {}",
    U"Restored the backup from {}. The save it replaced is the newest backup now.",
    U"Restored as a new save.",
    U"Kept as a new save.",
    U"That save is in a running game. Turn it off first.",
    U"That save couldn't be imported",
    U"This file is {} bytes. A Game Boy save is 32,768 bytes (32 KiB). Gold, Silver and Crystal saves can also carry "
    U"their clock, which makes them 32,812 or 32,816 bytes. A Game Boy Advance save is 131,072 bytes (128 KiB), "
    U"or 131,088 with mGBA's clock. Nothing was imported.",
    U"This file is the right size, but its save data doesn't add up, so it may be damaged or not a Pokémon save. "
    U"Nothing was imported.",
    U"This is not a {} save. Import it into the cartridge of the game it came from. Nothing was imported.",
    U"The file couldn't be read. Nothing was imported.",
    U"The save couldn't be exported",
    U"Poke Vault couldn't write the file. The details: {}",
    U"That didn't work",
    U"Your saves are unchanged. The details: {}",
    U"It failed halfway, and the save from before is not back in its place. The details: {}",
    U"The save is deleted, but its file is still there",
    U"Poke Vault no longer uses the file, and Undo still works. Windows didn't let it go: {}",
    U"That set-aside copy couldn't be read, so nothing was created.",
    U"The backup before this game failed: {}",
    U"The backup before this game didn't work. Your save is fine; the log has the details.",
    // Pokédex
    U"Owned {} / {}",
    U"— Minimise",
    U"All",
    U"Owned",
    U"Missing",
    U"No.{}",
    U"No Pokémon yet. Saved catches show here, and catches in a running game once it has loaded a save.",
    U"Nothing is missing. You own every Pokémon here!",
    U"Caught, not saved yet",
    // Transfer Pak
    U"{} · Transfer Pak",
    U"Put a cartridge in the Transfer Pak?",
    U"Pick the cartridge Stadium can use, then press Start.",
    U"Transfer Pak",
    U"Port {}",
    U"Empty",
    U"No thanks",
    U"Start",
    U"No save data yet",
    U"This save can't be read",
    U"In a running game",
    U"No Red, Blue or Yellow save to use yet.",
    U"No Game Boy Pokémon save to use yet.",
    U"The Transfer Pak holds one cartridge. Take it out first.",
    U"In the {} cartridge",
    U"From your saves",
    U"{} can't be used any more, so it was taken out.",
    U"Choose",
    U"Start",
    U"Back",
    U"Transfer Pak · Port {0} · {1}",
    U"PORT {}",
    U"Stadium couldn't read a ROM: its own, or that of the cartridge in the Transfer Pak. The details below "
    U"say which. Check that the dump is still in your ROMs folder, then try again.",
    U"The game stopped on its own, so nothing from this session was stored. Your saves are as they were "
    U"before. What the session did to {} was set aside: you can keep it from the Saves tab. Recover them "
    U"together if you traded.",
    U"The game didn't finish saving and close, so nothing from this session was stored. Your saves are as they were "
    U"before. What the session did to {} was set aside: you can keep it from the Saves tab. Recover them "
    U"together if you traded.",
    U"Poke Vault couldn't store {0}, so it stored none of the saves. They are as they were before. What "
    U"the session did to {1} was set aside: you can keep it from the Saves tab. Recover them together if "
    U"you traded.",
    U"Poke Vault couldn't store {0}, and {1} could not be put back as before. Its backup in the Saves tab "
    U"is from before this session. What the session did to {2} was set aside.",
    U"Save '{0}' kept the bytes of this session. The save from before it is the newest backup in {1}.",
    U"Save '{0}' was set aside at {1}.",
    U"{0} and {1}",
    U"{0}, {1}",
    // Game runtime
    U"Step {0} of {1}",
    U"◀ Back",
    U"Get the game runtime",
    U"Your games run in a game runtime made by the RetroArch team. Poke Vault downloads it once and keeps it in its own folder.",
    U"About {} MB, once",
    U"It goes to {}",
    U"Download",
    U"I have the files in a folder",
    U"Not now",
    U"Done ▶",
    U"You can go on. It keeps downloading in the background.",
    U"You can get it any time from Settings → Game runtime & BIOS.",
    U"Download",
    U"Check",
    U"Unpack",
    U"Getting started…",
    U"{0} % · {1} of {2} MB",
    U"{} %",
    U"about {} left",
    U"{} s",
    U"{} min",
    U"Pause",
    U"Resume",
    U"Cancel",
    U"Continue download",
    U"Paused",
    U"A download was stopped part way. It continues where it left off.",
    U"The game runtime is ready.",
    U"Poke Vault couldn't reach the download server. Check that this PC is online, then try again.",
    U"The server no longer has one of the files ({}). A folder that holds it works instead.",
    U"A file was not what Poke Vault expects ({}), so nothing was installed.",
    U"There isn't enough free space. About {} MB more are needed.",
    U"Poke Vault couldn't unpack the game runtime. Try again, or use a folder with the files already unpacked.",
    U"That folder doesn't hold everything Poke Vault needs ({} is missing).",
    U"Poke Vault couldn't write the game runtime into its folder.",
    U"The download server had a problem. Please try again a little later.",
    U"Try again",
    U"Use a folder instead",
    U"Choose the folder with the game runtime files",
    U"Getting the game runtime ready…",
    U"The game runtime needs a repair (Settings → Game runtime & BIOS).",
    U"Game runtime",
    U"Open ▶",
    U"◀ Settings",
    U"Runtime",
    U"Cores",
    U"Not installed",
    U"Needs a repair",
    U"Update available",
    U"Getting ready…",
    U"{} cores", // RtCoresList
    U"Check files",
    U"Repair",
    U"Update",
    U"Every file was checked. All as expected.",
    U"{} file(s) changed or missing. Repair fetches only what is needed.",
    U"A newer game runtime ({}) comes with this version of Poke Vault.",
    U"Newer game runtime files come with this version of Poke Vault.", // RtUpdateLineSame
    U"Turn the games off first",
    U"Installed in {}",
    U"Games run in {}, free software by the libretro team and the cores' authors.",
    U"Source: {}",
    U"Game runtime · {}",
    U"Windows permission",
    U"Your games talk to Poke Vault only inside this computer. One setting keeps it that way, so Windows never interrupts your games to ask about the network.",
    U"Windows will ask once for permission.",
    U"Adds a Windows Defender Firewall rule that blocks incoming connections to {} (this computer still reaches it).",
    U"Continue",
    U"Skip for now",
    U"If you skip, Windows may ask about the network while you play.",
    U"Waiting for Windows… Answer its question to go on.",
    U"No problem. Windows may ask about the network while you play.",
    U"This computer's settings don't allow it. You can still play; Windows may ask about the network.",
    U"That didn't work. You can still play; Windows may ask about the network.",
    U"All set. Windows won't ask about the network while you play.",
    U"Firewall rule",
    U"✓ Set",
    U"Not set",
    U"Old folder",
    U"Checking…",
    U"Can't tell",
    U"Fix",
    U"Remove",
    U"Windows may ask about the network while you play. Fix asks Windows once.",
    U"The rule is for an older game runtime folder. Fix replaces it; Windows asks once.",
    U"ROMs folder",
    U"Choose your ROMs folder",
    U"Choose another folder",
    U"Looking through {0} of {1} files…",
    U"Looking through the folder…",
    U"Found 1 game",
    U"Found {} games",
    U"No games found yet",
    U"Not recognised ({})",
    U"These files in {} are not dumps Poke Vault knows. They stay as they are.",
    U"Looks like {0} ({1}). Poke Vault reads {2}.",
    U"Looks like {0}, but another dump. Poke Vault reads {2}.",
    U"Not a supported game",
    U"This zip can't be read",
    U"Too big to be a supported game",
    U"Can't be read right now",
    U"Folder not found",
    U"Reconnect it to play",
    U"Folder not found: {}. Reconnect it and the games come back.",
    U"Folder not found: reconnect the ROMs folder to play",
    U"This cartridge can't be played in this version yet",
    U"This disc can't be played in this version yet",
    U"This game card can't be played in this version yet",
    U"New cartridge: {}",
    U"New disc: {}",
    U"New game card: {}",
    U"New games: {}",
    U"Use this folder for your ROMs?",
    U"Poke Vault will read your games from {}. Nothing there is copied or changed.",
    U"Use this folder",
    U"Where are your games?",
    U"Poke Vault reads the Pokémon games from a folder of your own ROM dumps (.gb, .gbc, .gba, .nds, .min, .z64, GameCube discs or .zip). Nothing is copied: the files stay where they are.",
    U"You can also choose it later in Settings.",
    U"Folder: {}",
    U"ROMs folder",
    U"Choose…",
    U"Not chosen yet",
    U"Close Poke Vault?",
    U"Your games are still running. Turn them off and store their saves before closing.",
    U"Turn off and close",
    U"Mute",
    U"Unmute",
    U"音量 / Volume",
    U"Undo",
    U"{0} is now in {1}",
    U"{} deleted",
    U"{0} is back in {1}",
    U"{} is back",
    U"Play",
    U"Choose",
    U"Back",
    U"Close",
    U"Tabs",
    U"Menu",
    U"Manage save",
    U"Filter",
    U"Undo",
    U"Open the Pokédex",
    U"UI sounds on · Ctrl+M turns them off",
    U"UI sounds off · Ctrl+M turns them on",
    U"Setting up the game runtime · click for details",
    U"Click the screen to play · click the shell for its menu",
    U"UI sounds on",
    U"UI sounds off",
    U"LB/RB",
    // The title strip's buttons
    U"Minimise",
    U"Maximise",
    U"Restore",
    U"Close",
    // RetroAchievements
    U"RetroAchievements",
    U"Off",
    U"Signing in…",
    U"Sign in…",
    U"Sign out",
    U"Hardcore",
    U"Nothing goes online until you sign in.",
    U"Hardcore: no save states, rewind, slow motion or cheats while you play.",
    U"Softcore: achievements unlock, but not as hardcore.",
    U"Sign in first to choose hardcore.", // RaHardcoreSignedOut
    U"Sign in to RetroAchievements",
    U"Your password goes to RetroAchievements once and is never kept. This PC keeps only a sign-in token, locked to your Windows account.",
    U"Username",
    U"Password",
    U"Show",
    U"Hide",
    U"Sign in",
    U"That username and password did not match.",
    U"RetroAchievements could not be reached. Check the connection and try again.",
    U"RetroAchievements could not sign you in just now. Try again later.",
    U"Signed in, but the token could not be kept on this PC.",
    U"Signed in as {}",
    U"Signed out. The token and your achievement lists are gone from this PC.",
    U"Please type your username and password.",
    U"RetroAchievements refused this account. Check it on the RetroAchievements website.",
    U"Could not sign out yet: the token is still on this PC. Trying again…",
    U"Signed out. Games already running stay signed in until you turn them off.",
    U"Sign in again…",
    U"RetroAchievements did not accept the saved sign-in. Please sign in again.",
    U"Achievements are off for this game: a setting would break hardcore.",
    U"You signed out while the game started, so it plays without achievements.",
    U"The game was turned off: its achievements sign-in could not be cleared from its settings.",
    U"Achievements",
    U"Put games on the shelf to see their achievements here.",
    U"Could not reach RetroAchievements. This is what was seen last.",
    U"RetroAchievements could not answer just now. This is what was seen last.",
    U"{}", // RaUnlockToast: the achievement's title alone
    U"{0} · {1} points",
    U"{0} · 1 point",
    U"{} achievements unlocked",
    U"The secure connection to RetroAchievements failed. Check the PC's date and time.",
    U"RetroAchievements' answer was too large to read.",
    U"RetroAchievements took too long. This is what was seen last.",
    U"Nothing is asked in this run.",
    U"Asked a moment ago. This is the newest.",
    U"{} (seen while playing, not checked yet)",
    U"Some games could not be read just now. They show what was seen last.",
    U"Scroll",
    // Game Boy Advance
    U"Link cable",
    U"This game needs the newer game runtime. Update it in Settings → Game runtime & BIOS.",
    // Super Game Boy colours and the link cable
    U"Link cable",
    U"Restart to connect?",
    U"{0} restarts to connect: the link cable needs the Gambatte emulator, which has no Super Game Boy colours.",
    U"{0} and {1} restart to connect: the link cable needs the Gambatte emulator, which has no Super Game Boy colours.",
    U"Anything since your last save in the game will be lost. Save in the game first!",
    U"Restart and connect",
    U"Back to mGBA and Super Game Boy colours?",
    U"{0} can restart on mGBA with its Super Game Boy colours and border.",
    U"{0} and {1} can restart on mGBA with their Super Game Boy colours and border.",
    U"Restart",
    U"Restarting…",
    U"{0} couldn't restart, so the link cable isn't connected.",
    U"{0} and {1} couldn't restart, so the link cable isn't connected.",
    U"A game is restarting. Try the link cable again once it's back.",
    U"{0}: a save from this session was set aside. You can keep it from the Saves tab.",
    // The Game Boy Advance link (gpSP)
    U"Restart both to link?",
    U"{0} and {1} restart to connect: the link cable needs another core. Achievements are off while they are linked.",
    U"Nothing earned while linked counts toward achievements.",
    U"Restart and link",
    U"Restart to link?",
    U"{0} restarts and {1} starts linked to it: the link cable needs another core. Achievements are off while they are linked.",
    U"Unplug and restart both?",
    U"{0} and {1} restart on mGBA, unlinked.",
    U"Keep linked",
    U"Unplug and restart",
    U"{0} turned off, so {1} restarts without the link.",
    U"The link couldn't be made, so the games restart without it.",
    U"The link was lost, so the games restart without it.",
    U"A Game Boy Advance game links only with another Game Boy Advance game.",
    U"Linking Game Boy Advance games needs the newer game runtime. Update it in Settings → Game runtime & BIOS.",
    U"The link needs the firewall rule from setup. Set it up in Settings → Game runtime & BIOS.",
    U"Achievements off",
    U"{0}: trading Pokémon in can stop this save's catch-'em-all achievement from ever unlocking.",
    U"{0}: owning any Pokémon the game can't give you itself, such as Mew, locks almost every achievement of this save for good.",
    U"{0}: catch your own {1} before trading one in. Their achievements only count this save's first one.", // CatchFirst
    U"{0}: Pokémon received while linked do not count toward the catch-'em-all achievement, and can stop it from unlocking.",
    U"Link anyway?",
    U"Link anyway",
    U"{0}'s save could not be stored, so the link was not made. Both games stay on their own.",
    // One game fullscreen (handheld menu)
    U"Fullscreen",
    U"Back to the stage",
    // GameCube
    U"A GameCube disc inside a .zip. Unzip it (or turn it into .rvz) so it can be played.",
    U"A GameCube disc. It is looked at once the game runtime is installed.",
    U"A GameCube disc ({}) that is not one of the supported games.",
    U"{} · Game Boy Advance",
    U"Put a Game Boy Advance in port 2?",
    U"Pick the save to play in the Game Boy Advance, then press Start.",
    U"No Ruby, Sapphire, Emerald, FireRed or LeafGreen save to use yet.",
    U"The Game Boy Advance needs your own BIOS file. Put it in the ROMs folder, or choose it in Settings. The game plays without it.",
    U"Game Boy Advance",
    U"Game Boy Advance · Port {0} · {1}",
    U"Pokémon Box",
    U"Put it in anyway?",
    U"Put it in anyway",
    U"{0} has no National Pokédex yet. Pokémon Box reads the Pokémon it deposits by their Hoenn Pokédex number as if it were the National one, so its achievements can unlock for the wrong Pokémon (Treecko counts as Bulbasaur). Get the National Pokédex first, or deposit from Emerald, FireRed or LeafGreen.",
    U"Box's reward Pokémon count the deposits of each Game Boy Advance game on their own.",
    U"This disc is not the one RetroAchievements accepts, so achievements are off for this game.",
    U"Game Boy Advance and DS BIOS",
    U"Found in the ROMs folder: {}",
    U"Chosen: {}",
    U"Not found. GameCube games play; their Game Boy Advance port needs it.",
    U"Choose…",
    U"That file is not a Game Boy Advance BIOS.",
    U"Game Boy Advance BIOS",
    U"This disc couldn't be checked with RetroAchievements, so achievements are off for now. It is checked again the next time the app starts.",
    U"The chosen file is gone: {}",
    U"The chosen file is not a Game Boy Advance BIOS: {}",
    // On-screen controls
    U"Show controls on screen",
    U"Keyboard",
    U"Controller",
    U"Bksp",
    U"Enter",
    U"Space",
    U"Num{}",
    U"LT",
    U"RT",
    // Shelves (the consoles' names are in games.json)
    U"All",
    U"All",
    U"{} · 1 game",
    U"{0} · {1} games",
    U"Shelves",
    // GameCube follow-ups
    U"Before you start",
    U"Save in a Pokémon Center first",
    U"{0} trades and deposits Pokémon only with a {1} game that was saved inside a Pokémon Center. If you saved somewhere else, turn {0} off, play {1} on its own and save in a Pokémon Center.",
    U"If {0} doesn't find the Game Boy Advance, click the TV and pick Restart the Game Boy Advance.",
    U"Don't show again",
    U"▶ Start",
    U"Restart the Game Boy Advance",
    U"The Game Boy Advance turns off and on again",
    U"Restart the Game Boy Advance?",
    U"{0} keeps running. The Game Boy Advance in port 2 turns off and on again, back at its last save.",
    U"The Game Boy Advance could not be restarted. Try again.",
    U"Memory card file",
    U"No memory card file yet · the game makes one when you save",
    U"1 block",
    U"{} blocks",
    U"Saved {}",
    U"The file is damaged: its size doesn't match its blocks",
    U"The game's file on its memory card",
    U"GameCube memory card file (.gci)",
    U"Import a memory card file into {}",
    U"Export the memory card file of {}",
    U"Memory card file imported · the one before is in Backups",
    U"That isn't a GameCube memory card file (.gci): it has {} bytes. Nothing was imported.",
    U"That memory card file is damaged: its size doesn't match its blocks. Nothing was imported.",
    U"That memory card file is from another game or another region's disc. Import a {} file made with the same disc. Nothing was imported.",
    U"Import .gci",
    U"Export .gci",
    U"Cartridge save", // SvN64Name: a Nintendo 64 game's own save, in its FlashRAM
    U"The game's save in its cartridge", // SvN64Count
    U"Saved", // SvN64ListSaved: the short line of a Nintendo 64 game with a save, in lists
    U"No save yet", // SvN64ListNone
    U"Saved in the cartridge's FlashRAM", // SvN64Saved
    U"No save yet · the game makes one when you save", // SvN64None
    U"Game runtime save (.srm)", // SvN64Filter
    U"Game runtime save (.srm)", // SvN64ExportFilter
    U"Save imported · the one before is in Backups", // SvN64Imported
    U"This file is {} bytes. Import the game runtime's save (.srm, 296,960 bytes). Nothing was imported.", // SvN64ImportWrongSize
    U"This game keeps its save in the cartridge's FlashRAM, and that file holds none: an EEPROM (.eep), SRAM (.sra) or "
    U"Controller Pak (.mpk) file, or an .srm whose FlashRAM is empty. Nothing was imported.", // SvN64ImportNoFlash
    U"This is a FlashRAM file alone (.fla, 131,072 bytes). Emulators write it in different byte orders and nothing in it "
    U"tells which, so it isn't read. Import the game runtime's save (.srm) instead. Nothing was imported.", // SvN64ImportOrder
    U"Import .srm", // SvN64Import
    U"Export .srm", // SvN64Export
    U"Fullscreen picture",
    U"Whole-number keeps every pixel the same size",
    U"Fit",
    U"Whole-number",
    // The link cable item of a game that runs without the firewall rule
    U"The link cable needs the firewall rule. Set it in Settings → Game runtime & BIOS.",
    // The RetroAchievements mark in the top row
    U"RetroAchievements: signed in as {}. The sign-in is checked when a game starts.",
    U"RetroAchievements didn't accept the saved sign-in. Sign in again in Settings → RetroAchievements.",
    // Settings: the Super Game Boy border
    U"Super Game Boy border",
    // The handheld menu: the cable item turned off, its reason under it (the tooltip says the rest)
    U"Needs the firewall rule",
    U"Needs the link core",
    // The hint bar on the stage, the close confirmation, the Super Game Boy border switch
    U"F1–F4",
    U"Change tab",
    U"Choose game",
    U"Back to the game",
    U"Close the app?",
    U"Off keeps the colours. Games started from now on use it.",
    U"Achievements on",
    U"Sign-in refused",
    U"Playing on the stage",
    // The achievements panel
    U"Achievements", // BcKicker
    U"Achievements of {} (Ctrl+A)", // BcTabTip
    U"Achievements (Ctrl+A)", // BcTabTipNone
    U"No set", // BcTabNoSet
    U"{0} / {1} unlocked", // BcCount
    U"{0} / {1} points", // BcPoints
    U"Softcore", // BcSoftcore
    U"Hardcore", // BcHardcore
    U"Beaten", // BcBeaten
    U"Completed", // BcCompleted
    U"Mastered", // BcMastered
    U"Next: {}", // BcNext
    U"{}", // BcUpdated
    U"Updated {} · Refresh (F5)", // BcRefreshTip
    U"Offline · {}", // BcOffline
    U"All", // BcShowAll
    U"Missing", // BcShowMissing
    U"Unlocked", // BcShowUnlocked
    U"Missable", // BcMissable
    U"Progression", // BcProgression
    U"Win", // BcWin
    U"Sort", // BcSort
    U"Set order", // BcSortSet
    U"Unlocked first", // BcSortUnlocked
    U"Newest first", // BcSortNewest
    U"Points", // BcSortPoints
    U"Rarest", // BcSortRarest
    U"By type", // BcSortType
    U"Today", // BcToday
    U"Yesterday", // BcYesterday
    U"Date not known", // BcDateUnknown
    U"Others", // BcOthers
    U"NEW", // BcNew
    U"Set updated · {} new", // BcSetUpdated
    U"Unlocked {0} · {1}", // BcUnlockedAt
    U"Dates show while you play this game", // BcNewestOff
    U"Unlocked · date not known · {}", // BcUnlockedUnknown
    U"Seen while playing · RetroAchievements not asked since", // BcPendingLine
    U"Missable: can be missed for good in a playthrough", // BcTypeMissable
    U"Progression: a step through the game", // BcTypeProgression
    U"Win condition: it beats the game", // BcTypeWin
    U"Earned by {} % of players", // BcRarity
    U"Earned by {0} % of players, {1} % in hardcore", // BcRarityHc
    U"Sign in to RetroAchievements to see your achievements here.", // BcSignedOut
    U"Earn badges as you play your Pokémon games. The account is free.", // BcSignedOutWhy
    U"Open Settings → RetroAchievements", // BcOpenSettings
    U"RetroAchievements has no achievements for this version.", // BcNoSet
    U"Another release of this game may have them.", // BcNoSetMuted
    U"Poke Vault can't ask about this dump.", // BcUnknownRom
    U"Pick a game on the shelf to see its achievements here.", // BcNoGame
    U"Asking RetroAchievements…", // BcLoading
    U"Not asked yet. Press Refresh.", // BcNotAsked
    U"Nothing here with these choices.", // BcEmptyFilter
    U"Close (Esc)", // BcCloseTip
    U"Achievements", // BcMenuItem
    U"Off for this game", // BcOffForGame
    U"Could not be read just now · this is what was seen last", // BcNotRead
    U"Expand", // HintExpand
    U"Show", // HintShow
    U"Sort", // HintSort
    U"Refresh", // HintRefresh
    U"Shelf", // HintShelf
    U"Type to jump", // HintTypeJump
    U"A–Z", // KeyAtoZ
    U"Missable: {} · can be missed for good", // BcMissableTip
    U"Progression: {}", // BcProgressionTip
    U"Win conditions: {}", // BcWinTip
    U"{} pts", // BcPointsShort
    U"Now in hardcore · {0}", // BcToastUpgrade
    U"Game beaten · {0}", // BcToastBeaten
    U"Completed! {0}", // BcToastCompleted
    U"Mastered! {0}", // BcToastMastered
    U"{0}/{1}", // BcToastAll
    U"{0} achievements unlocked while in fullscreen", // RaFsSummary
    U"{0} · Click or press Ctrl+A to see them", // RaFsSummaryDetail
    U"Open the achievements panel", // RaFsSummaryTip
    U"{0} / {1} · {2} pts", // ShelfLineCount
    U"Mastered {0}", // ShelfMasteredOn
    U"Completed {0}", // ShelfCompletedOn
    U"See this game's achievements", // ShelfLineTip
    U"Show progress on the shelf", // RaShelfSwitch
    U"Show challenges and counts while playing", // RaCharmsSwitch
    U"Challenge over", // CharmOver
    U"{0} / {1}", // CharmCount
    U"{0}%", // CharmPercent
    U"+{0}", // CharmMore
    U"RetroAchievements", // TcKicker
    U"{0}'s Trainer Card", // TcTitle
    U"Your Trainer Card", // TcTitleNone
    U"Your Trainer Card", // TcProfileTip
    U"Recent", // TcRecent
    U"Almost there", // TcAlmost
    U"Don't miss", // TcDontMiss
    U"Hall of Fame", // TcHall
    U"Search", // TcSearch
    U"Refresh all", // TcRefreshAll
    U"Checking {0} of {1} games", // TcChecking
    U"{0} pts hardcore", // TcHardcorePts
    U"{0} pts softcore", // TcSoftcorePts
    U"Site total {0}", // TcSiteTotal
    U"{0} unlocked", // TcUnlocked
    U"{0} of {1} games started", // TcStartedGames
    U"{0} beaten · {1} mastered", // TcBeatenMastered
    U"By console", // TcByConsole
    U"This session", // TcThisSession
    U"Recently played", // TcRecentlyPlayed
    U"{0}/{1}", // TcPlayedCount
    U"Not played on this PC yet", // TcNotPlayedHere
    U"Unlocks you earn while you play show here with their time. Below, your games by when you last played them here.", // TcRecentNote
    U"{0}/{1} · {2} to go · {3} pts", // TcAlmostLine
    U"{0}/{1} · {2} to master in hardcore", // TcAlmostMaster
    U"No game is half done yet. The games you play most show up here.", // TcAlmostEmpty
    U"Missables you have not unlocked yet. Poke Vault can't see where you are in the game.", // TcMissNote
    U"{0} left", // TcMissLeft
    U"No missable achievements at risk in the games you have started.", // TcMissEmpty
    U"Mastered before the update", // TcMasteredBefore
    U"Completed before the update", // TcCompletedBefore
    U"+{0} new", // TcHallNew
    U"Beat a game and its plaque comes here.", // TcHallEmpty
    U"Type to search every game's achievements", // TcSearchHint
    U"Nothing matches “{0}”.", // TcSearchNone
    U"{0} found", // TcSearchCount
    U"Beat a game", // TcStar1
    U"Complete or master a game", // TcStar2
    U"Beat five games", // TcStar3
    U"Unlock an achievement in every game that has a set", // TcStar4
    U"Master a game (every achievement in hardcore)", // TcStar5
    U"No stars yet", // TcTierPlain
    U"Bronze card", // TcTierBronze
    U"Copper card", // TcTierCopper
    U"Silver card", // TcTierSilver
    U"Gold card", // TcTierGold
    U"Black card", // TcTierBlack
    U"Nothing asked yet. Press Refresh all to see your progress.", // TcNothingAsked
    U"All games ▶", // TcAllGames
    U"Your Trainer Card: every game's achievements", // TcAllGamesTip
    U"RetroAchievements asked to slow down. Try again in a minute.", // TcSlowDown
    U"Section", // HintSection
    U"Open game", // HintOpenGame
    U"That game is no longer on the shelf.", // GameLeftShelf
    U"C", // BtnC
    U"Shake", // BtnShake
    U"Power", // BtnPower
    U"Another version of a game", // RomsGroupOtherVersion
    U"Not a supported game", // RomsGroupNotSupported
    U"Event distribution carts", // RomsGroupEventCart
    U"Can't be played", // RomsGroupNotPlayable
    U"Waiting for the game runtime", // RomsGroupNeedsRuntime
    U"Can't be read", // RomsGroupCannotRead
    U"An event distribution cart, not a game: {}", // RomsEventCart
    U"{} needs the Voice Recognition Unit, which no emulator has, so it can't be played", // RomsNeedsVoiceUnit
    U"Looks like {0}, but untranslated or another version. Poke Vault reads {2}; a translation patch is yours to apply.", // RomsNeedsPatch
    U"No achievements for this version", // PlayNoAchievementsVersion
    U"This game is already running. A cable joins two different games.", // LinkSameGame
    U"These two Game Boy games can't trade or battle with each other.", // GbOtherFamily
    U"Kanto", // DexKanto
    U"Johto", // DexJohto
    U"Hoenn", // DexHoenn
    U"Sinnoh", // DexSinnoh
    U"Unova", // DexUnova
    U"{0} {1}", // DexSectionChip: "Hoenn No.252"
    U"Jump to {0} {1}", // DexJumpTip: "Jump to No.252 Treecko"
    U"In 1 save", // DexInOneSave
    U"In {} saves", // DexInSaves
    U"No picture yet: a Game Boy Advance or DS Pokémon game in your ROMs folder brings it.", // DexPictureFrom
    U"No picture yet: a DS Pokémon game in your ROMs folder brings it.", // DexPictureFromSinnoh
    U"No picture yet: a Black or White game in your ROMs folder brings it.", // DexPictureFromUnova
    U"In your saves", // DexCardSaves
    U"Not in any save yet.", // DexCardNone
    U"and {} more", // DexCardMore
    U"Generation", // HintGeneration
    U"???", // DexUnknownName
    U"Play a second copy", // CopyItem
    U"{0} ({1})", // CopyName: "Trading Card Game (2)", the second copy
    U"Achievements count in one copy at a time.", // CopyAchievementsOff
    U"Second copy", // CopyKicker
    U"A second {0}", // CopyTitle
    U"Each copy plays its own save. The one {0} is using stays with it.", // CopyIntro: the other copy's name
    U"New empty save", // CopyNewSave
    U"Starts a new game, kept in your saves", // CopyNewSaveMeta
    U"Connect the link cable to {0}", // CopyConnect
    U"A new save couldn't be made, so nothing started.", // CopyNewSaveFailed
    U"Pick a save that isn't in use.", // CopyNoneFree
    U"Save {0}", // CopySaveNumber: a save whose contents Poke Vault does not read, by its place among the game's saves
    U"Play another copy", // CopyItemAnother: the first copy has ended, the one left offers another
    U"Another copy", // CopyKickerAnother
    U"This copy plays with achievements.", // CopyWithAchievements
    U"This copy plays without achievements: they count in one copy at a time.", // CopyWithoutAchievements
    U"Display", // SetCatDisplay: the Settings category of what the screen shows
    U"Folders", // SetCatFolders: the Settings category of the saves and ROMs folders
    U"Game runtime & BIOS", // SetCatRuntime
    U"Account", // RaAccountRow
    U"Trainer Card", // SetTrainerCardRow
    U"Category", // HintCategory: LB/RB on the Settings page
    U"Your achievements unlock as you play, with your account.", // RaSignedInLine
    U"START", // LegendStart: the Start button's name as printed on the consoles (the controls' legend and drawings)
    U"SELECT", // LegendSelect
    U"POWER", // LegendPower: the Pokémon mini's power button
    U"Stick", // LegendStick: a controller's control stick in the legend
    U"Arrows", // LegendArrows: the four arrow keys as one key in the legend
    U"Legend", // ControlsLegend: Show controls on screen, one line pairing each button with its key
    U"Off", // ControlsOff
    U"Full", // ControlsFull: a key cap on every drawn button
    U"Light buttons when pressed", // SetLightButtons: a drawn button lights while its key or controller button is held
    U"Controls", // ControlsCardShow: a game's menu item, the legend in its card until closed
    U"Hide controls", // ControlsCardHide
    U"DS screens", // SetDsLayout
    U"Auto", // DsLayoutAuto
    U"Stacked", // DsLayoutStacked
    U"Side by side", // DsLayoutSide
    U"For DS games started from now on. Auto puts them side by side in a short window.", // SetDsLayoutNote
    U"Trading with other games is not available yet", // DsNoTrading
    U"{0} runs on its own: the other games are turned off first.", // GameRunsAlone
    U"Cursor", // BtnCursor: the DS's touch cursor (a controller's right stick)
    U"Touch", // BtnTouch: the DS's touch (a controller's right trigger)
    U"{0} will be turned off.", // AloneLeadNames: the running games' names, joined
    U", ", // NamesComma: between names, "Red, Blue and Gold"
    U" and ", // NamesAnd: before the last name
    U"Mouse", // LegendMouse: what touches the DS's bottom screen without a controller (the legend's key)
    U"Nintendo DS: your own BIOS and firmware, from the ROMs folder.", // SetDsBiosOwn
    U"Nintendo DS: the built-in BIOS and firmware ({} not found).", // SetDsBiosBuiltin: what is missing for the player's own
    U"your BIOS and firmware", // SetDsBiosPartAll
    U"the BIOS", // SetDsBiosPartBios: both halves
    U"the ARM7 BIOS", // SetDsBiosPartArm7
    U"the ARM9 BIOS", // SetDsBiosPartArm9
    U"the firmware", // SetDsBiosPartFirmware
    U"Bonus", // SubsetKindBonus: a subset's kind on its tag, as RetroAchievements names it
    U"Challenge", // SubsetKindChallenge
    U"Specialty", // SubsetKindSpecialty
    U"Exclusive", // SubsetKindExclusive
    U"Subset", // SubsetKindOther
    U"{0} / {1} · {2} / {3} pts", // BcSubsetCount: a subset section's unlocked of all, then its points
    U"Choose subsets", // BcChooseSubsets: opens the game's page on RetroAchievements
    U"Opens this game's page on RetroAchievements in your browser: its Subset Configuration button picks the sets RetroArch loads.", // BcChooseSubsetsTip
    U"This subset's list: All, Missing or Unlocked (Enter steps through them).", // BcSubsetShowTip
    U"RetroAchievements", // RaSubsetsNoteKicker
    U"Subsets load with the game", // RaSubsetsNoteTitle
    U"Bonus subsets are on for your account: RetroArch loads them with the game. Choose them on RetroAchievements.", // RaSubsetsNote
    U"Open RetroAchievements", // RaSubsetsOpen: the account's settings page in the browser
    U"Got it", // RaSubsetsGotIt
    U"Bonus subsets load with the game", // RaSubsetsRow: Settings, with the button to choose them on the site
    U"Subsets: {0} / {1} unlocked · {2} pts", // TcSubsetsLine: the Trainer Card, apart from the games' counts
    U"Achievements", // RaStepTitle: the first run's RetroAchievements step
    U"Unlock achievements as you play your Pokémon games, with a free RetroAchievements account. Every badge you earn shows in the Badge Case and on your Trainer Card.", // RaStepBody
    U"Create a free account", // RaStepCreate: the site's sign-up page in the browser
    U"Skip for now", // RaStepSkip
    U"You can sign in any time in Settings → RetroAchievements.", // RaStepLater
    U"Signed in as {}", // RaStepSignedIn
    U"Fast-forward {}×", // FastMenuOn: a game's menu item, turns fast-forward on at that speed
    U"Normal speed", // FastMenuOff: a game's menu item while it runs fast
    U"Fast-forward", // FastMenuItem: the item turned off (its reason under it)
    U"▶▶ {}×", // FastTag: on the handheld while it runs fast
    U"Fast-forward is off while a link cable is in: linked games run at normal speed.", // FastOffCable
    U"Not while a cable is in", // FastOffCableShort
    U"This game runs at normal speed only.", // FastOffGame: a GameCube game, a Transfer Pak cartridge in use
    U"Normal speed only", // FastOffGameShort
    U"Fast-forward needs the firewall rule: set it up in Settings → Game runtime & BIOS.", // FastOffRule
    U"Needs the firewall rule", // FastOffRuleShort
    U"Fast-forward could not be switched. Try again.", // FastFailed
    U"Fast-forward speed", // SetFastSpeed
    U"L3 on a controller or Ctrl+F switches it on and off. For games started from now on.", // SetFastSpeedNote
    U"Fast", // LegendFast: the legend's fast-forward pair (L3 or Ctrl+F)
    U"Next game", // LegendNextGame: the legend's pair for the switch between open games (R3)
    U"Get an event Pokémon", // GiftItem
    U"Get an event gift", // GiftItemCart: FireRed, LeafGreen
    U"{0} · from your event cartridge", // GiftRowCart
    U"Then, on the game's title menu: MYSTERY GIFT, WONDER CARDS, WIRELESS COMMUNICATION. The game saves the card by itself.", // GiftCartHow
    U"{0} starts again to receive it, and plays without achievements until you take the cartridge away. Anything you haven't saved in the game is lost.", // GiftCartRestart
    U"The save has no MYSTERY GIFT yet. First fill in the questionnaire at a Poké Mart's counter with LINK TOGETHER WITH ALL, then save the game.", // GiftCartLocked
    U"Getting ready…", // GiftCartStarting: the line under the cartridge
    U"Open MYSTERY GIFT in the game", // GiftCartWaiting
    U"The {0} is in {1}. The delivery man upstairs in any Pokémon Center has it for you.", // GiftCartDone
    U"The event cartridge stopped. {0} starts again without it.", // GiftCartLost
    U"The event cartridge could not be connected. {0} goes on without it.", // GiftCartFailed
    U"Event gift for {0}", // GiftTitleCart
    U"Take the event cartridge away?", // GiftCartStopTitle
    U"{0} starts again without it, with achievements as before. Anything you haven't saved in the game is lost.", // GiftCartStopLead
    U"Keep it in", // GiftCartStopKeep
    U"Take it away", // GiftCartStopGo
    U"{0} · over Wi-Fi", // GiftRowWifi
    U"{0} starts again with its Wi-Fi on. Anything you haven't saved in the game is lost.", // GiftWifiRestart
    U"Then, on the game's menu: MYSTERY GIFT, RECEIVE GIFT, GET VIA NINTENDO WFC. The deliveryman in any Pokémon Center hands it to you.", // GiftWifiHow
    U"Then, on the game's menu: MYSTERY GIFT, RECEIVE GIFT, GET VIA NINTENDO WFC. The deliveryman in any Poké Mart hands it to you.", // GiftWifiHow4
    U"The save has no MYSTERY GIFT yet. First, in Jubilife City's TV station, tell the man on the third floor EVERYONE HAPPY WI-FI CONNECTION, then save the game.", // GiftWifiLocked
    U"First, a certificate from a Wii", // GiftWifiNeeds
    U"Nintendo's Wi-Fi closed in 2014, so Poke Vault answers the game in its place, on this PC only. The game asks for proof: the certificate \"Wii NWC Prod 1\", which every Wii carries.", // GiftWifiWhy
    U"Poke Vault can't include it. Search online for how to dump \"Wii NWC Prod 1\" from your Wii, then choose its two files here: the certificate and its private key. They're needed once, and the key isn't kept.", // GiftWifiFiles
    U"Choose the files…", // GiftWifiChoose
    U"Certificate and key", // GiftWifiFilter
    U"The certificate works. The wheel is ready.", // GiftWifiReady
    U"No certificate was found in those files.", // GiftWifiNoCertificate
    U"That's another certificate. The games trust \"Wii NWC Prod 1\".", // GiftWifiOther
    U"Only the certificate was found. Choose its private key with it, both at once.", // GiftWifiNoKey
    U"The private key has a password. Remove the password first, then choose it again.", // GiftWifiKeyLocked
    U"That private key doesn't belong to this certificate.", // GiftWifiKeyOther
    U"Windows couldn't prepare the certificate. Try again.", // GiftWifiKeysFailed
    U"Another program is using a connection the gift needs ({0}). Close it and try again.", // GiftWifiPort
    U"Another game is waiting for its gift. One at a time.", // GiftWifiBusy
    U"Open MYSTERY GIFT in the game", // GiftWifiWaiting
    U"Connected", // GiftWifiTalking
    U"Receive it in the game", // GiftWifiFound
    U"{1} found its gift: {0}. Receive it in the game.", // GiftWifiDone
    U"Take the gift box away", // GiftWifiAway
    U"Event gifts", // GiftKicker
    U"Event Pokémon for {0}", // GiftTitle
    U"From {0} · {1}", // GiftRowMeta: the trainer it comes from, the event
    U"Already in this save", // GiftHave
    U"The Pokémon you send in the trade is gone for good, so pick one you can part with.", // GiftWarnLost
    U"One spin a day, for all your games together. The wheel has only what this save doesn't have yet.", // GiftWheelReady
    U"{0}! It's yours until you collect it.", // GiftWheelWon
    U"You've had today's spin. The wheel turns again tomorrow.", // GiftWheelSpent
    U"{0} still waits for you in {1}. Collect it there, then you can spin again.", // GiftWheelElsewhere
    U"This save has every one of them.", // GiftWheelAll
    U"The spin couldn't be written to Poke Vault's folder, so the wheel didn't turn.", // GiftWheelNotKept
    U"You collect it by a trade, and the Pokémon you send is gone for good.", // GiftWheelTrade
    U"{0} of {1} in this save", // GiftWheelCount
    U"Spin", // GiftSpin
    U"Spinning…", // GiftSpinning
    U"{0} is on this wheel. A save of {1} that owns it can't earn almost any of its RetroAchievements, for good. You can let it go if you win it.", // GiftLocksSpin
    U"You're signed in to RetroAchievements, and {0} is on this wheel. Owning it locks almost every achievement of {1} on this save, for good. You can let it go if you win it.", // GiftLocksSpinSignedIn
    U"Collecting {0} locks almost every RetroAchievements achievement of {1} on this save, for good.", // GiftLocks
    U"You're signed in to RetroAchievements: collecting {0} locks almost every achievement of {1} on this save, for good. It can't be undone.", // GiftLocksSignedIn
    U"RetroAchievements: on this save, collecting {0} now locks {1} for good.", // GiftLocksSome: {1} the achievements' titles
    U"You're signed in to RetroAchievements: {0} would lock {1} on this save for good.", // GiftLocksSomeSignedIn
    U"Some prizes would lock RetroAchievements achievements on this save: {0}. You can let them go if you win one.", // GiftLocksSpinSome
    U"Let it go", // GiftLetGo
    U"{0} starts again for the cable: anything you haven't saved in the game is lost.", // GiftRestart
    U"Then, in any Pokémon Center: talk to the receptionist at the Cable Club, choose TRADE CENTER and use the table.", // GiftHow
    U"Then, upstairs in any Pokémon Center: talk to the receptionist of the TRADE CENTER and use the table. She lets you in once Professor Elm has the Mystery Egg.", // GiftHowUpstairs: Gold, Silver, Crystal
    U"Download and connect", // GiftDownload
    U"Connect", // GiftConnect: its file is already here
    U"Downloading…", // GiftDownloading
    U"The archive couldn't be reached. Check the connection and try again.", // GiftOffline
    U"The archive didn't send the file Poke Vault expects, so it isn't used. Try again later.", // GiftBadFile
    U"The file couldn't be written to Poke Vault's folder.", // GiftNotKept
    U"{0} event box", // GiftBoxName: in the cable's toast
    U"Go to the Trade Center", // GiftBoxWaiting: the line under the box
    U"Connected", // GiftBoxConnected
    U"Pick the Pokémon to send", // GiftBoxChoosing
    U"Trading… leave the cable in", // GiftBoxTrading
    U"{0} is in your game", // GiftBoxDone
    U"{0} is in {1} now, and the game has saved. Turn it off and on to leave the Trade Center.", // GiftDoneToast: the room has no way out
    U"{0} is in {1} now, and the game has saved. Choose CANCEL to leave the table.", // GiftDoneUpstairsToast
    U"The trade isn't finished", // GiftStopTitle
    U"{0} hasn't saved the trade yet. Stopping now can leave it stuck, and the trade may not count.", // GiftStopLead
    U"Keep trading", // GiftStopKeep
    U"Unplug anyway", // GiftStopUnplug
    U"Turn off anyway", // GiftStopTurnOff
};
static_assert(std::size(kEnglish) == (size_t)Str::Count, "string table and enum class Str differ in size");

// The texts that name one game have {0} and no {1}; those that name two have both (checked when
// the app is built, so a name is never left out or a placeholder shown).
constexpr bool has_text(const char32_t* s, const char32_t* part) {
    for (; *s; ++s) {
        const char32_t* a = s;
        const char32_t* b = part;
        while (*a && *b && *a == *b) ++a, ++b;
        if (!*b) return true;
    }
    return false;
}
constexpr bool names_one(Str id) { return has_text(kEnglish[(size_t)id], U"{0}") && !has_text(kEnglish[(size_t)id], U"{1}"); }
constexpr bool names_two(Str id) { return has_text(kEnglish[(size_t)id], U"{0}") && has_text(kEnglish[(size_t)id], U"{1}"); }
static_assert(names_one(Str::RelinkLeadOne) && names_two(Str::RelinkLeadTwo), "restart dialog names");
static_assert(names_one(Str::SgbOfferLeadOne) && names_two(Str::SgbOfferLeadTwo), "Super Game Boy offer names");
static_assert(names_one(Str::RelinkFailed) && names_two(Str::RelinkFailedTwo), "restart failure names");
static_assert(names_one(Str::RestartSetAside), "set-aside name");
static_assert(names_two(Str::CopyName) && names_one(Str::CopyTitle) && names_one(Str::CopyConnect) && names_one(Str::CopyIntro), "second copy names");
static_assert(names_one(Str::CatchTradeBlocks) && names_one(Str::CatchTradeLocks) && names_one(Str::CatchNotCounted) && names_one(Str::Gen3SaveNotStored), "catch-'em-all names");
static_assert(names_two(Str::CenterLead) && names_one(Str::CenterRestart), "Pokémon Center reminder names");
static_assert(names_one(Str::GiftRowCart) && names_one(Str::GiftCartRestart) && names_two(Str::GiftCartDone) && names_one(Str::GiftCartLost) && names_one(Str::GiftCartFailed) && names_one(Str::GiftTitleCart) &&
                  names_one(Str::GiftCartStopLead), "event cartridge names");
static_assert(names_one(Str::GiftRowWifi) && names_one(Str::GiftWifiRestart) && names_one(Str::GiftWifiPort) && names_two(Str::GiftWifiDone), "Wi-Fi gift names");
static_assert(names_two(Str::CatchFirst) && names_two(Str::GiftLocksSome) && names_two(Str::GiftLocksSomeSignedIn) && names_one(Str::GiftLocksSpinSome), "locked achievement names");
static_assert(names_two(Str::GiftLocksSpin) && names_two(Str::GiftLocksSpinSignedIn) && names_two(Str::GiftLocks) && names_two(Str::GiftLocksSignedIn), "achievement lock names");
static_assert(names_one(Str::GiftWheelWon) && names_two(Str::GiftWheelElsewhere) && names_two(Str::GiftWheelCount), "event wheel names");
static_assert(names_one(Str::GiftTitle) && names_two(Str::GiftRowMeta) && names_one(Str::GiftRestart) && names_one(Str::GiftBoxName) && names_one(Str::GiftBoxDone) &&
                  names_two(Str::GiftDoneToast) && names_two(Str::GiftDoneUpstairsToast) && names_one(Str::GiftStopLead), "event gift names");
static_assert(names_one(Str::GbaRestartLead), "Game Boy Advance restart names");
static_assert(names_two(Str::Gen3LinkLead) && names_two(Str::Gen3StartLead) && names_two(Str::Gen3UnplugLead) && names_two(Str::Gen3PartnerLeft), "link names");

const std::array<String, (size_t)Str::Count>& english() {
    static const std::array<String, (size_t)Str::Count> s = [] {
        std::array<String, (size_t)Str::Count> a;
        for (size_t i = 0; i < a.size(); i++) a[i] = kEnglish[i];
        return a;
    }();
    return s;
}

} // namespace

const String& tr(Str id) { return english()[(size_t)id]; }

String format_str(const String& pattern, std::initializer_list<String> args) {
    const std::vector<String> a(args);
    String out;
    for (size_t i = 0; i < pattern.size(); i++) {
        if (pattern[i] == U'{') {
            size_t j = i + 1, n = 0;
            bool digits = false;
            while (j < pattern.size() && pattern[j] >= U'0' && pattern[j] <= U'9') n = n * 10 + (pattern[j++] - U'0'), digits = true;
            if (j < pattern.size() && pattern[j] == U'}' && n < a.size()) {
                out += a[digits ? n : 0];
                i = j;
                continue;
            }
        }
        out.push_back(pattern[i]);
    }
    return out;
}

String fill(const String& pattern, const String& arg) { return pattern.replaced(U"{}", arg); }

String fill_first(const String& pattern, const String& arg) {
    const size_t at = pattern.indexOf(U"{}");
    if (at == String::npos) return pattern;
    return pattern.substr(0, at) + arg + pattern.substr(at + 2);
}

String u8(const std::string& s) { return Unicode::FromUTF8(s); }
String u8(const char* s) { return Unicode::FromUTF8(s); }
String u8(const std::filesystem::path& p) { return Unicode::FromUTF8(platform::path_utf8(p)); }

String last_played_line(const std::string& at) {
    if (at.empty()) return tr(Str::DetailNeverPlayed);
    const app::played::When w = app::played::when(at, platform::timestamp_human().substr(0, 10));
    switch (w.day) {
    case app::played::Day::Today: return tr(Str::DetailPlayedToday).replaced(U"{}", Unicode::FromUTF8(w.text)).trimmed();
    case app::played::Day::Yesterday: return tr(Str::DetailPlayedYesterday).replaced(U"{}", Unicode::FromUTF8(w.text)).trimmed();
    case app::played::Day::Date: return tr(Str::DetailLastPlayed).replaced(U"{}", Unicode::FromUTF8(w.text));
    default: return tr(Str::DetailLastPlayed).replaced(U"{}", Unicode::FromUTF8(at)); // not a stored time: as it is
    }
}

String play_time(int hours, int minutes) {
    return Unicode::FromUTF8(app::played::time(hours, minutes, tr(Str::SvPlayTime).toUTF8(), tr(Str::SvPlayTimeMinutes).toUTF8()));
}

Str subset_kind_str(const std::string& type) {
    std::string t;
    for (char c : type) t += (char)std::tolower((unsigned char)c);
    if (t == "bonus") return Str::SubsetKindBonus;
    if (t == "challenge") return Str::SubsetKindChallenge;
    if (t == "specialty") return Str::SubsetKindSpecialty;
    if (t == "exclusive") return Str::SubsetKindExclusive;
    return Str::SubsetKindOther;
}

} // namespace pv::ui

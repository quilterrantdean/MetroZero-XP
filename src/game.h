#pragma once
// The one place that describes the game MetroZero runs. Everything game-specific that the rest of
// the code needs (names shown to the user, ROM fingerprint, save layout) lives here, so the
// launcher, packaging and tests do not hard-code it.
//
// Target: Metroid: Zero Mission, revision 0 of the USA (AGB-BMXE), European (AGB-BMXP), Japanese
// (AGB-BMXJ) and Chinese iQue (AGB-BMXC) releases, and the Russian fan translation of the USA ROM.
//
// Nothing here is game data: these are only identifiers and a fingerprint of the user's own ROM.

#include <cstddef>
#include <string_view>

#ifndef N_
#define N_(text) text  // marks text for translation where it is defined (see app/i18n.h)
#endif

namespace metrozero::game {

// Shown in the launcher, dialogs and error messages.
inline constexpr const char* kTitle = "Metroid: Zero Mission";
// Used for shortcuts, default export names, etc. (no characters that are invalid in file names).
inline constexpr const char* kFileSafeTitle = "Metroid - Zero Mission";
inline constexpr const char* kMakerCode = "01";  // 0xB0, 2 bytes (Nintendo)
inline constexpr std::size_t kRomSize = 8 * 1024 * 1024;

// The releases MetroZero runs. The emulator runs any of them; what differs between them is where
// the game keeps a few things MetroZero reads or patches (cheats, Redux Mode, widescreen, Auto
// Morph Ball), the save's version string, and the language the launcher starts in.
//
// SHA-1s: USA, Europe and Japan are the ROMs the community decompilation (metroidret/mzm) builds;
// all five were checked against the maintainer's own files on 2026-12-16. The Russian release is
// a fan translation of the USA ROM: same code and RAM layout as USA, only text and graphics differ.
//
// RAM layout: IWRAM below 0x03005000 (equipment, Samus, backgrounds, camera, scrolls) is the same
// in every release. The Chinese (iQue) release moves the block of globals from 0x03005440 up by
// 0x720, which includes gTilemapAndClipPointers. Code addresses differ in the European and
// Chinese releases; each address below was found by matching the USA code around it.
enum class Region : unsigned char { USA, Europe, Japan, China, Russia };

struct Release {
    Region region;
    const char* id;                 // config / log id: "usa", "eur", "jpn", "chn", "rus"
    const char* name;               // English name, shown through tr(): "USA", "Europe", ...
    const char* title_with_region;  // "Metroid: Zero Mission (USA)"
    const char* sha1;               // SHA-1 of the exact dump (lowercase hex)
    // GBA cartridge header (0xA0..0xBF) of the exact dump.
    const char* header_title;       // 0xA0, 12 bytes
    const char* game_code;          // 0xAC, 4 bytes
    unsigned revision;              // 0xBC
    unsigned char reserved[2];      // 0xBE..0xBF (a translation patch may write these)
    // Version string the game writes at SRAM offset kSaveHeaderOffset on first boot.
    std::string_view save_header;
    // IWRAM address of gTilemapAndClipPointers (u32 pTilemap, then u32 pClipCollisions).
    unsigned tilemap_and_clip;
    // ROM offset of the code in SpriteCheckOnScreen that the widescreen sprite patch rewrites.
    unsigned sprite_check_code;
    // Launcher language when the player has not picked one; nullptr = the system's language
    // among the European cartridge's (English, French, German, Spanish, Italian).
    const char* language;
};

inline constexpr Release kReleases[] = {
    {Region::USA, "usa", N_("USA"), "Metroid: Zero Mission (USA)",
     "5de8536afe1f0078ee6fe1089f890e8c7aa0a6e8", "ZEROMISSIONE", "BMXE", 0, {0x00, 0x00},
     "ZeroMissionUSAver005", 0x03005450, 0x0000DE44, "en"},
    {Region::Europe, "eur", N_("Europe"), "Metroid: Zero Mission (Europe)",
     "0fd107445a42e6f3a3e5ce8c865f412583179903", "ZEROMISSIONP", "BMXP", 0, {0x00, 0x00},
     "ZeroMissionEURver005", 0x03005450, 0x0000DEF8, nullptr},
    {Region::Japan, "jpn", N_("Japan"), "Metroid: Zero Mission (Japan)",
     "096f07685a3dc9286e71aa0b761f233b5efa2fcd", "ZEROMISSIONJ", "BMXJ", 0, {0x00, 0x00},
     "ZeroMissionJPNver005", 0x03005450, 0x0000DE44, "ja"},
    {Region::China, "chn", N_("China"), "Miteluode: Lingdian Renwu (China)",
     "4703576c63f4c279520a1cc527937a37097a2fe6", "ZEROMISSIONC", "BMXC", 0, {0x00, 0x00},
     "ZeroMissionJPNver005", 0x03005B70, 0x00010924, "zh-CN"},
    {Region::Russia, "rus", N_("Russian translation"), "Metroid: Zero Mission (Russian translation)",
     "0615be587b2fdd1db53b453da6e5f449203241cc", "ZEROMISSIONE", "BMXE", 0, {0x36, 0xF8},
     "ZeroMissionUSAver005", 0x03005450, 0x0000DE44, "ru"},
};
inline constexpr std::size_t kReleaseCount = sizeof(kReleases) / sizeof(kReleases[0]);
inline constexpr std::size_t index_of(Region r) { return std::size_t(r); }

// The release whose code layout a ROM has, from its game code (0xAC..0xAF). USA when the data is
// too short or the code is unknown, so tests with blank data behave like the USA ROM. The Russian
// translation shares the USA code, so this returns USA for it: their layouts are the same.
inline const Release& layout_of(const unsigned char* rom, std::size_t size) {
    if (rom && size >= 0xB0 && rom[0xAC] == 'B' && rom[0xAD] == 'M' && rom[0xAE] == 'X') {
        switch (rom[0xAF]) {
            case 'P': return kReleases[index_of(Region::Europe)];
            case 'J': return kReleases[index_of(Region::Japan)];
            case 'C': return kReleases[index_of(Region::China)];
            default: break;
        }
    }
    return kReleases[index_of(Region::USA)];
}

// Releases that are recognised only so the error message can say what the file is.
struct OtherRelease {
    const char* sha1;       // exact dump, or nullptr to match on the game code alone
    const char* game_code;  // 0xAC
    const char* name;       // shown to the user, through tr()
};

inline constexpr OtherRelease kOtherReleases[] = {
    {"58986c4d6f2e5ccdc04936cc8b7c9d378570710c", "BMXE", N_("the USA beta (prototype)")},
    {"3c0b7ccd303c30ac5c4ffc9fb0aa7137a533ad69", "BMXP", N_("the European beta (prototype)")},
    {nullptr, "BMXP", N_("another European dump or revision")},
    {nullptr, "BMXJ", N_("another Japanese dump or revision")},
    {nullptr, "BMXC", N_("another Chinese (iQue) dump or revision")},
};

// Battery save: 32 KiB SRAM (the ROM carries the SRAM_V113 library string).
inline constexpr std::size_t kSaveSize = 32 * 1024;
// Every release writes its file-select options block at SRAM offset 0 on first boot: a checksum
// and its inverse (8 bytes, they change), a few counters, then a version string
// (SaveFileScreenOptions.ZeroMissionVer_Text in the community decompilation), see
// Release::save_header. Used to reject saves from other games.
inline constexpr std::size_t kSaveHeaderOffset = 0x1C;

// Samus's equipment in IWRAM, used by the cheats menu. Layout from the community decompilation
// (struct Equipment at gEquipment); the address matches the well-known GameShark codes:
//   +0 u16 max energy   +2 u16 max missiles   +4 u8 max super missiles   +5 u8 max power bombs
//   +6 u16 energy       +8 u16 missiles       +A u8 super missiles       +B u8 power bombs
//   +C u8 beam/bomb flags  +D activation  +E u8 suit/misc flags  +F activation
inline constexpr unsigned kEquipmentAddress = 0x03001530;
// +0xE/+0xF u8 suit/misc ability flags (collected / switched on); bit 6 is the Morph Ball.
inline constexpr unsigned kSuitMorphBall = 1u << 6;

// Samus's state (struct SamusData at gSamusData in the community decompilation). +0 u8 pose,
// +0x12 u16 x, +0x14 u16 y (feet), in 1/4-pixel units.
inline constexpr unsigned kSamusDataAddress = 0x030013D4;

}  // namespace metrozero::game

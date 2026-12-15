/// \file
/// \brief UMAPINFO: map information lumps of the Doom source ports (ported from Doom Legacy 1.x).
///
/// The text is parsed by the bundled libdoom-umapinfo (thirdparty/umapinfo) and the assignments
/// are stored here. Several UMAPINFO lumps can be loaded, later assignments replace earlier ones.

#ifndef g_umapinfo_h
#define g_umapinfo_h 1

#include <string>
#include <vector>

#include "doomtype.h"

/// A string that UMAPINFO has set. An empty set string means "clear" for some keys.
struct umi_str_t
{
    bool set = false;
    std::string s;
};

/// bossaction of a map, usable only for the monsters that end a map.
struct umi_bossaction_t
{
    unsigned thing;   ///< index in the UMAPINFO thing table
    unsigned special; ///< line special
    unsigned tag;     ///< sector tag
};

/// episode menu entry
struct umi_episode_t
{
    std::string patch; ///< picture of the menu item
    std::string name;  ///< name when there is no picture
    std::string key;   ///< hot key
};

enum umi_flags_e
{
    UMA_endgame_enabled = 0x01,  ///< endgame true
    UMA_endgame_disabled = 0x02, ///< endgame false
    UMA_endgame_field = 0x03,
    UMA_endbunny = 0x04,          ///< end the game after the map, show the bunny
    UMA_endcast = 0x08,           ///< end the game after the map, show the cast call
    UMA_nointermission = 0x10,    ///< skip the "level finished" screen
    UMA_bossactions_clear = 0x20, ///< clear the default boss actions
};

/// everything UMAPINFO says about one map
struct umi_map_t
{
    byte episode = 0; ///< 0 for Doom 2 style maps (MAPxx)
    byte map = 0;
    byte flags = 0; ///< umi_flags_e
    unsigned partime = 0;

    umi_str_t author, label, levelname, intertext, intertextsecret, interbackdrop, intermusic,
        nextmap, nextsecret, music, skytexture, levelpic, exitpic, enterpic, endpic;
    std::vector<umi_bossaction_t> bossactions;
};

class UMAPINFO
{
  public:
    std::vector<umi_map_t> maps;
    std::vector<umi_episode_t> episodes;
    bool episodes_clear = false; ///< UMAPINFO removed the default episodes

    /// Parses UMAPINFO text and merges it into the data. Returns the library error code (0 = ok).
    int Parse(const byte *text, unsigned len);
    void Clear();
    /// The entry of a map, or NULL. Doom 2 style maps are looked up with episode 0.
    const umi_map_t *Find(int episode, int map) const;
    bool Empty() const
    {
        return maps.empty() && episodes.empty() && !episodes_clear;
    }
};

extern UMAPINFO umapinfo;

/// (Re)loads the UMAPINFO lumps of all open files into umapinfo. Defined in g_mapinfo.cpp.
void UMI_LoadAll();
/// The UMAPINFO entry of a map by its lump name ("E1M3", "MAP07"), or NULL.
const umi_map_t *UMI_ForMap(const std::string &lumpname);

/// "MAP07" gives episode 0 and map 7, "E2M3" episode 2 and map 3. Returns false for other names.
bool UMI_ParseMapname(const char *name, int *episode, int *map);
#endif

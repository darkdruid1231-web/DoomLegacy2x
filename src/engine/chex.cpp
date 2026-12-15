/// \file
/// \brief Chex Quest support, a port of 1x p_chex.c (Chex1_PatchEngine, Chex_safe_pictures).

#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <vector>

#include "chex.h"
#include "doomtype.h"
#include "dstrings.h"
#include "hardware/hw_spritelight.h"
#include "info.h"
#include "w_wad.h"
#include "z_zone.h"

void Chex1_PatchEngine()
{
    // new texts
    const char *quit1 = "Don't give up now...do\nyou still wish to quit?";
    const char *quit2 = "please don't leave we\nneed your help!";

    text[TXT_QUITMSG] = quit1;
    for (int i = TXT_QUITMSG1; i <= TXT_QUITMSG7; i++)
        text[i] = quit2;
    text[TXT_QUIT2MSG] = quit1;
    for (int i = TXT_QUIT2MSG1; i <= TXT_QUIT2MSG6; i++)
        text[i] = quit2;

    text[TXT_GOTARMBONUS] = "picked up slime repellant.";
    text[TXT_GOTSTIM] = "picked up bowl of fruit.";
    text[TXT_GOTHTHBONUS] = "picked up glass of water.";
    text[TXT_GOTMEDIKIT] = "picked up bowl of vegetables.";
    text[TXT_GOTMEDINEED] = "vegetables are REALLY good for you!";
    text[TXT_GOTARMOR] = "Picked up the Chex(R) Armor.";
    text[TXT_GOTMEGA] = "Picked up the Super Chex(R) Armor!";
    text[TXT_GOTSUPER] = "Supercharge Breakfast!";
    text[TXT_GOTSUIT] = "Slimeproof Suit";
    text[TXT_GOTBERSERK] = "SPOOOON!!!!";
    text[TXT_GOTINVIS] = "Semi-invisibility suit.";
    text[TXT_GOTVISOR] = "Light amplification goggles";

    text[TXT_GOTBLUECARD] = "picked up a blue key.";
    text[TXT_GOTYELWCARD] = "picked up a yellow key.";
    text[TXT_GOTREDCARD] = "picked up a red key.";

    text[TXT_GOTCLIP] = "picked up mini zorch recharge.";
    text[TXT_GOTCLIPBOX] = "Picked up a mini zorch pack.";
    text[TXT_GOTROCKET] = "Picked up a Propulsor recharge.";
    text[TXT_GOTROCKBOX] = "Picked up a 5 pack of propulsor zorch.";
    text[TXT_GOTCELL] = "Picked up a Phasing zorcher recharge.";
    text[TXT_GOTCELLBOX] = "Picked up a phasing zorcher pack.";
    text[TXT_GOTSHELLS] = "Picked up 4 large zorcher recharges.";
    text[TXT_GOTSHELLBOX] = "Picked up a large zorcher pack (20)";
    text[TXT_GOTBACKPACK] = "Picked up a zorchpack.";
    text[TXT_GOTBFG9000] = "Oh, yes.You got the LAZ device!";
    text[TXT_GOTCHAINGUN] = "You got a rapid zorcher!";
    text[TXT_GOTCHAINSAW] = "You got the super bootspork!";
    text[TXT_GOTLAUNCHER] = "You got the zorch propulsor!";
    text[TXT_GOTPLASMA] = "You got the phasing zorcher!";
    text[TXT_GOTSHOTGUN] = "You got the large zorcher!";

    text[TXT_STSTR_DQDON] = "Invincible mode on.";
    text[TXT_STSTR_DQDOFF] = "Invincible mode off.";
    text[TXT_STSTR_FAADDED] = "Zorch Added.";
    text[TXT_STSTR_KFAADDED] = "Zorch and keys added.";
    text[TXT_STSTR_CHOPPERS] = "Eat Chex!";

    text[TXT_NIGHTMARE] = "careful. this will be tough.\ndo you wish to continue?\n\npress y or n.";

    // death messages. 1x has "%'s" in some of these, which is no format, 2x has "%s's".
    text[TXT_DEATHMSG_SUICIDE] = "%s needs to be more careful\n";
    text[TXT_DEATHMSG_TELEFRAG] = "%s was standing in the wrong spot\n";
    text[TXT_DEATHMSG_FIST] = "%s ate from the spoon of %s\n";
    text[TXT_DEATHMSG_GUN] = "%s was zorched by %s\n";
    text[TXT_DEATHMSG_SHOTGUN] = "%s took a large zorch from %s\n";
    text[TXT_DEATHMSG_MACHGUN] = "%s was rapidly zorched by %s\n";
    text[TXT_DEATHMSG_ROCKET] = "%s almost dodged %s's propulsor\n";
    text[TXT_DEATHMSG_GIBROCKET] = "%s was hit by %s's propulsor\n";
    text[TXT_DEATHMSG_PLASMA] = "%s was phased by %s\n";
    text[TXT_DEATHMSG_BFGBALL] = "%s couldn't escape %s's LAZ either\n";
    text[TXT_DEATHMSG_CHAINSAW] = "%s was fed from %s's bootspork\n";
    text[TXT_DEATHMSG_PLAYUNKNOW] = "%s was zorched by %s\n";
    text[TXT_DEATHMSG_HELLSLIME] = "%s can't swim in slime\n";
    text[TXT_DEATHMSG_NUKE] = "%s can't swim in slime\n";
    text[TXT_DEATHMSG_SUPHELLSLIME] = "%s can't swim in slime\n";
    text[TXT_DEATHMSG_SPECUNKNOW] = "%s needs to be more careful\n";
    text[TXT_DEATHMSG_BARRELFRAG] = "%s was zorched by %s\n";
    text[TXT_DEATHMSG_BARREL] = "%s needs to be more careful\n";
    text[TXT_DEATHMSG_POSSESSED] = "A felmoid slimed %s\n";
    text[TXT_DEATHMSG_SHOTGUY] = "%s was slimed by a bipedicus\n";
    text[TXT_DEATHMSG_TROOP] = "%s was slimed by an armored bipedicus\n";
    text[TXT_DEATHMSG_SERGEANT] = "%s was slimed by a cycloptis\n";
    text[TXT_DEATHMSG_BRUISER] = "%s fell victim to the flembrane\n";
    text[TXT_DEATHMSG_DEAD] = "%s was slimed\n";

    // monster changes: the felmoids and bipedicuses only fight in melee, the flembrane is a
    // wide one that stands still
    mobjinfo[MT_POSSESSED].missilestate = NULL;
    mobjinfo[MT_POSSESSED].meleestate = &states[S_POSS_ATK1];

    mobjinfo[MT_SHOTGUY].missilestate = NULL;
    mobjinfo[MT_SHOTGUY].meleestate = &states[S_SPOS_ATK1];

    mobjinfo[MT_BRUISER].speed = 0;
    mobjinfo[MT_BRUISER].radius = 48;

    // coronas (1x sprite_light[]): other dynamic light colours for the plasma, rocket and BFG
    // lights (1x RGBA(r,g,b,a), here 0xAARRGGBB), and no lights for the Doom torches and lamps
    sprite_light[LT_PLASMA].dynamic_color.Unpack(0xff500000);
    sprite_light[LT_PLASMAEXP].dynamic_color.Unpack(0xff500000);
    sprite_light[LT_ROCKET].dynamic_color.Unpack(0xfff74040);
    sprite_light[LT_ROCKETEXP].dynamic_color.Unpack(0xfff74040);
    sprite_light[LT_BFG].dynamic_color.Unpack(0xfff74040);
    sprite_light[LT_BFGEXP].dynamic_color.Unpack(0xffa04040);
    for (int i = LT_BLUETALL; i <= LT_REDSMALL; i++)
        sprite_light[i].splgt_flags = 0;
    sprite_light[LT_COLUMN].light_yoffset = 3.0f;
    sprite_light[LT_CANDLE].splgt_flags = 0;
    sprite_light[LT_CANDLEABRE].splgt_flags = 0;
}

// the pictures of Doom that chex.wad has left in, with the byte sum of the lump (1x chex_repl[])
struct chex_picture_t
{
    const char *orig_name;
    const char *replace_name; // NULL: nothing is drawn
    uint64_t checksum;
};

static const chex_picture_t chex_repl[] = {
    {"PFUB1", "CREDIT", 0x00B251DC},    // bunny
    {"PFUB2", "CREDIT", 0x007B517E},    // bunny
    {"VICTORY2", "CREDIT", 0x002F5EE5}, // spikes
    {"ENDPIC", "TITLEPIC", 0x006BFE6B}, // bloody marine
    {"INTERPIC", "M_DOOM", 0x004C2CBE}, // wall
    {"M_EPI1", NULL, 0x000A5FF0},       // Doom episode 1 title
};

const char *Chex_SafePicture(const char *name)
{
    for (size_t i = 0; i < sizeof(chex_repl) / sizeof(chex_repl[0]); i++)
    {
        if (strncasecmp(name, chex_repl[i].orig_name, 8))
            continue;

        int lump = fc.FindNumForName(name);
        if (lump < 0)
            return name;

        // 1x W_lump_checksum: the sum of the bytes
        int size = fc.LumpLength(lump);
        std::vector<byte> data(size > 0 ? size : 1);
        fc.ReadLump(lump, &data[0]);
        uint64_t sum = 0;
        for (int k = 0; k < size; k++)
            sum += data[k];

        if (sum == chex_repl[i].checksum)
            return chex_repl[i].replace_name; // it is the one of Doom
        return name;
    }
    return name;
}

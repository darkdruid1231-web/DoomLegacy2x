// Emacs style mode select   -*- C++ -*-
// Software water and fog effects (1.x r_data.c fweff / linedef 300-304).
#ifndef r_fogwater_h
#define r_fogwater_h 1

// 1.x fogwater_effect_e. Letters in a sidedef "#aaaX" texture select these.
enum fogwater_effect_e
{
    FW_colormap = 0,
    FW_clear,
    FW_cast,
    FW_fogfluid,
    FW_inside,
    FW_foglite,
    FW_fogdust,
    FW_fogsheet,
    FW_num
};

enum
{
    FWF_water = 1,
    FWF_fog = 2,
    FWF_opaque_water = 3,
    FWF_solid_floor = 4,
    FWF_index = 0x03,
    FWF_default_alpha = 0x40,
    FWF_default_effect = 0x80
};

void R_Clear_FW_effect();
int R_Create_FW_effect(int special_linedef, const char *tstr);
void R_UpdateFogWater();
int R_GetFWEffect(int index);
int R_GetFWAlpha(int index);
bool R_FW_IsFog(int effect);

#endif

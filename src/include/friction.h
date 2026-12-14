// Pure rules of 1x P_GetFriction (p_map.c:316-400): which sectors and 3D floors a thing is
// standing on for the purpose of floor friction.
#ifndef friction_h
#define friction_h

namespace friction
{

/// p_map.c:327: friction is only varied for MBF, and for the players in Boom, and never for things
/// that do not touch the floor by nature (noclip, no gravity).
inline bool VariesWithSector(bool variable_friction, bool mbf, bool boom, bool is_player,
                             bool noclip_or_nogravity)
{
    return variable_friction && (mbf || (boom && is_player)) && !noclip_or_nogravity;
}

/// p_map.c:352: the thing is on the sector floor, or (MBF) on the floor of the Boom water control
/// sector (a sector with a height model, "modelsec").
inline bool OnSectorFloor(int z, int floorheight, bool mbf, bool has_water_model,
                          int model_floorheight)
{
    return z <= floorheight || (mbf && has_water_model && z <= model_floorheight);
}

/// p_map.c:373: the thing is on a 3D floor or embedded in it.
inline bool OnFFloor(int z, int top, int mobj_top, int bottom)
{
    return z <= top && mobj_top > bottom;
}

/// p_map.c:391: nothing touched means the thing is in the air.
const float AIR_FRICTION = 0xFFF0 / 65536.0f;

} // namespace friction

#endif

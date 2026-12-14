// Pure rules of 1x P_SetTranslucencies (p_fab.c:230-300): which state ranges get a translucency
// table, from the "translucency" setting and the MF_TRANSLUCENT flag of the owning thing type.
#ifndef translucency_h
#define translucency_h

namespace translucency
{

/// cv_translucency values (p_fab.c:93): Off, Auto, Boom, Legacy, All.
enum Setting
{
    OFF,
    AUTO,
    BOOM,
    LEGACY,
    ALL,
};

enum Enable
{
    TE_off,
    TE_boom, ///< only the Boom things, without the Legacy extensions
    TE_ext,  ///< Boom things and Legacy extensions, when flagged
    TE_all,  ///< every range, independent of the flag
};

/// p_fab.c:291 translucency_en_table
inline Enable EnableFor(int setting)
{
    switch (setting)
    {
        case OFF:
            return TE_off;
        case AUTO:
            return TE_ext;
        case BOOM:
            return TE_boom;
        case LEGACY:
            return TE_ext;
        default:
            return TE_all;
    }
}

/// p_fab.c:253: is the state range translucent?
/// \param legacy_extension the range is a Legacy extension (not in Boom)
/// \param noflag           the range does not look at MF_TRANSLUCENT
/// \param type_flagged     the thing type has MF_TRANSLUCENT
inline bool RangeTranslucent(Enable e, bool legacy_extension, bool noflag, bool type_flagged)
{
    switch (e)
    {
        case TE_off:
            return false;
        case TE_all:
            return true;
        case TE_boom:
            if (legacy_extension)
                return false;
            // fall through to the flag test
        default:
            return noflag || type_flagged;
    }
}

} // namespace translucency

#endif

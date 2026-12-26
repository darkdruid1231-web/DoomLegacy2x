// Test helper for run_extnodes_test.py: rebuilds one map of a WAD with ZDBSP and writes its extended
// nodes (XNOD, ZNOD, XGLN or ZGLN), to make test maps for the extended node loader (p_extnodes.cpp).
// usage: zdbsp_ext_driver <in.wad> <out.wad> <map> <xnod|znod|xgln|zgln>
#include <stdio.h>
#include <string.h>
#include <stdexcept>
#include "zdbsp.h"
#include "wad.h"
#include "processor.h"

struct FLevel;
void ShowView(FLevel *) {} // the map viewer is not part of the library build

int main(int argc, char **argv)
{
    if (argc < 5)
        return 2;
    const char *mode = argv[4];
    BuildNodes = true;
    if (!strcmp(mode, "xnod"))
        CompressNodes = true;
    else if (!strcmp(mode, "znod"))
    {
        CompressNodes = true;
        ForceCompression = true;
    }
    else if (!strcmp(mode, "xgln") || !strcmp(mode, "zgln"))
    {
        BuildGLNodes = true;
        CompressNodes = true;
        CompressGLNodes = true;
        ForceCompression = mode[0] == 'z';
    }
    else
        return 2;

    try
    {
        FWadReader inwad(argv[1]);
        FWadWriter outwad(argv[2], inwad.IsIWAD());
        int lump = 0, max = inwad.NumLumps();
        while (lump < max)
        {
            if (inwad.IsMap(lump) && stricmp(inwad.LumpName(lump), argv[3]) == 0)
            {
                FProcessor builder(inwad, lump);
                builder.Write(outwad);
                lump = inwad.LumpAfterMap(lump);
            }
            else
                lump++;
        }
        outwad.Close();
    }
    catch (std::exception &e)
    {
        printf("%s\n", e.what());
        return 1;
    }
    return 0;
}

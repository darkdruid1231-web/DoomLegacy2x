// Emacs style mode select   -*- C++ -*-
//-----------------------------------------------------------------------------
//
// Copyright (C) 2026 by DooM Legacy Team.
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
//-----------------------------------------------------------------------------

/// \file
/// \brief Maps with prebuilt extended nodes in the NODES lump.
///
/// 1x p_extnodes.c supports DeepBSP ("xNd4") and ZDBSP ("XNOD", "ZNOD" = zlib compressed) nodes.
/// Those replace the vertexes, segs, subsectors and nodes of the map.  This also reads the ZDoom
/// extended GL node formats (XGLN, XGL2, XGL3 and their compressed ZGLN, ZGL2, ZGL3 forms), which
/// are loaded as GL v5 data (minisegs, partner segs, vertices that are not in the VERTEXES lump).

#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <zlib.h>

#include "doomdata.h"
#include "doomdef.h"
#include "console.h"
#include "g_map.h"
#include "m_swap.h"
#include "r_defs.h"
#include "tables.h"
#include "w_wad.h"
#include "z_zone.h"

namespace
{
enum node_format_e
{
    NF_NONE,
    NF_DEEPBSP, ///< "xNd4\0\0\0\0", with SEGS and SSECTORS lumps in the DeepBSP formats
    NF_XNOD,    ///< ZDBSP, uncompressed
    NF_ZNOD,    ///< ZDBSP, zlib compressed
    NF_XGLN,    ///< ZDoom GL nodes v1, 16-bit linedefs
    NF_ZGLN,
    NF_XGL2,    ///< v2, 32-bit linedefs
    NF_ZGL2,
    NF_XGL3,    ///< v3, 32-bit node partition lines
    NF_ZGL3,
};

struct format_name_t
{
    const char *name;
    node_format_e format;
};

const format_name_t format_names[] = {
    {"XNOD", NF_XNOD}, {"ZNOD", NF_ZNOD}, {"XGLN", NF_XGLN}, {"ZGLN", NF_ZGLN},
    {"XGL2", NF_XGL2}, {"ZGL2", NF_ZGL2}, {"XGL3", NF_XGL3}, {"ZGL3", NF_ZGL3},
};

node_format_e DetectFormat(const byte *data, int len)
{
    if (len <= 8)
        return NF_NONE;
    if (!memcmp(data, "xNd4\0\0\0\0", 8))
        return NF_DEEPBSP;
    for (size_t i = 0; i < sizeof(format_names) / sizeof(format_names[0]); i++)
        if (!memcmp(data, format_names[i].name, 4))
            return format_names[i].format;
    return NF_NONE;
}

bool IsCompressed(node_format_e f)
{
    return f == NF_ZNOD || f == NF_ZGLN || f == NF_ZGL2 || f == NF_ZGL3;
}

bool IsGL(node_format_e f)
{
    return f >= NF_XGLN;
}

/// Inflates the zlib stream after the 4 byte header.  Returns a malloc'ed buffer, or NULL.
byte *Inflate(const byte *data, int len, int &outsize)
{
    z_stream zs;
    memset(&zs, 0, sizeof(zs));
    zs.next_in = const_cast<byte *>(data + 4);
    zs.avail_in = len - 4;
    if (inflateInit(&zs) != Z_OK)
        return NULL;

    int cap = 3 * len;
    byte *out = (byte *)malloc(cap);
    if (!out)
    {
        inflateEnd(&zs);
        return NULL;
    }
    zs.next_out = out;
    zs.avail_out = cap;

    int err;
    while ((err = inflate(&zs, Z_SYNC_FLUSH)) == Z_OK)
    {
        // output buffer is full, grow it and go on
        if (cap > (256 << 20)) // the nodes of any real map are far smaller than this
        {
            err = Z_MEM_ERROR;
            break;
        }
        byte *bigger = (byte *)realloc(out, 2 * cap);
        if (!bigger)
        {
            err = Z_MEM_ERROR;
            break;
        }
        out = bigger;
        zs.next_out = out + cap;
        zs.avail_out = cap;
        cap *= 2;
    }

    outsize = zs.total_out;
    inflateEnd(&zs);
    if (err != Z_STREAM_END)
    {
        free(out);
        return NULL;
    }
    return out;
}

/// Bounds checked little-endian reader, any read past the end makes it fail for good.
class Reader
{
    const byte *p, *end;

  public:
    bool bad;

    Reader(const byte *data, int len) : p(data), end(data + len), bad(false) {}

    bool Have(size_t n)
    {
        if (bad || size_t(end - p) < n)
            bad = true;
        return !bad;
    }
    // is there room for count records of the given size (guards against huge counts)
    bool HaveRecords(Uint32 count, size_t size)
    {
        return Have(size_t(count) * size);
    }
    Uint8 U8()
    {
        if (!Have(1))
            return 0;
        return *p++;
    }
    Uint16 U16()
    {
        if (!Have(2))
            return 0;
        Uint16 v;
        memcpy(&v, p, 2);
        p += 2;
        return SHORT(v);
    }
    Uint32 U32()
    {
        if (!Have(4))
            return 0;
        Uint32 v;
        memcpy(&v, p, 4);
        p += 4;
        return LONG(v);
    }
    Sint16 S16() { return Sint16(U16()); }
    Sint32 S32() { return Sint32(U32()); }
};

void BadNodes(const char *what)
{
    I_Error("Extended nodes: %s.\n", what);
}

/// 1x GetOffset: distance from the start of the linedef side to the start of the seg
fixed_t SegOffset(const vertex_t *v1, const vertex_t *ls)
{
    double dx = (v1->x - ls->x).Float();
    double dy = (v1->y - ls->y).Float();
    return fixed_t(float(floor(sqrt(dx * dx + dy * dy))));
}
} // namespace

// Fills in the sector pointers, offset and angle of a seg that is part of a linedef.
// Common to the segs of all formats.
static void SetupLineSeg(Map *m, seg_t *seg, int linedef, int side)
{
    if (linedef < 0 || linedef >= m->numlines)
        BadNodes("seg with a bad linedef");
    if (side != 0 && side != 1)
        BadNodes("seg with a bad side");

    line_t *ldef = &m->lines[linedef];
    if (!ldef->sideptr[side])
        BadNodes("seg on a missing sidedef");

    seg->linedef = ldef;
    seg->side = side;
    seg->sidedef = ldef->sideptr[side];
    seg->frontsector = ldef->sideptr[side]->sector;
    seg->backsector = ((ldef->flags & ML_TWOSIDED) && ldef->sideptr[side ^ 1])
                          ? ldef->sideptr[side ^ 1]->sector
                          : NULL;
}

static void SetupSegGeometry(seg_t *seg)
{
    seg->angle = R_PointToAngle2(seg->v1->x, seg->v1->y, seg->v2->x, seg->v2->y);
    float dx = (seg->v2->x - seg->v1->x).Float();
    float dy = (seg->v2->y - seg->v1->y).Float();
    seg->length = sqrt(dx * dx + dy * dy);
}

// Reads the nodes shared by DeepBSP, XNOD and XGLN/XGL2: 16-bit partition lines, 32-bit children.
static void ReadNode16(Reader &r, node_t *no)
{
    no->x = r.S16();
    no->y = r.S16();
    no->dx = r.S16();
    no->dy = r.S16();
    for (int j = 0; j < 2; j++)
        for (int k = 0; k < 4; k++)
            no->bbox[j].box[k] = r.S16();
    for (int j = 0; j < 2; j++)
        no->children[j] = r.U32();
}

static void CheckChildren(Map *m, node_t *nodes, int numnodes, int numsubsectors)
{
    for (int i = 0; i < numnodes; i++)
        for (int j = 0; j < 2; j++)
        {
            Uint32 c = nodes[i].children[j];
            if (c & NF_SUBSECTOR)
            {
                if ((c & ~NF_SUBSECTOR) >= Uint32(numsubsectors))
                    BadNodes("node with a bad subsector");
            }
            else if (c >= Uint32(numnodes))
                BadNodes("node with a bad child");
        }
}

// ---- DeepBSP ----------------------------------------------------------------------------------

#pragma pack(push, 1)
struct deepseg_t
{
    Sint32 v1, v2;
    Uint16 angle, linedef;
    Sint16 side;
    Uint16 offset;
};
struct deepsubsector_t
{
    Uint16 num_segs;
    Sint32 firstseg;
};
#pragma pack(pop)

// ---- ZDBSP and the ZDoom GL formats ------------------------------------------------------------

// The vertices of the extended node data: those of the VERTEXES lump, followed by new ones.
// Non-GL formats append the new ones to the map's vertex array (1x P_LoadNodes_ZDBSP), GL formats
// keep them in glvertexes, where GL v5 segs expect them.
static void ReadVertices(Map *m, Reader &r, bool gl)
{
    Uint32 orgVerts = r.U32();
    Uint32 newVerts = r.U32();
    if (r.bad || !r.HaveRecords(newVerts, 8))
        BadNodes("truncated vertices");
    if (orgVerts != Uint32(m->numvertexes))
        BadNodes("vertex count does not match the VERTEXES lump");

    if (gl)
    {
        m->numglvertexes = newVerts;
        m->glvertexes = (vertex_t *)Z_Malloc(newVerts * sizeof(vertex_t) + 1, PU_LEVEL, 0);
        for (Uint32 i = 0; i < newVerts; i++)
        {
            m->glvertexes[i].x.setvalue(r.S32());
            m->glvertexes[i].y.setvalue(r.S32());
        }
        return;
    }

    if (newVerts == 0)
        return;

    vertex_t *all = (vertex_t *)Z_Malloc((orgVerts + newVerts) * sizeof(vertex_t), PU_LEVEL, 0);
    memcpy(all, m->vertexes, orgVerts * sizeof(vertex_t));
    for (Uint32 i = 0; i < newVerts; i++)
    {
        all[orgVerts + i].x.setvalue(r.S32());
        all[orgVerts + i].y.setvalue(r.S32());
    }

    // the lines point into the old array
    for (int i = 0; i < m->numlines; i++)
    {
        m->lines[i].v1 = all + (m->lines[i].v1 - m->vertexes);
        m->lines[i].v2 = all + (m->lines[i].v2 - m->vertexes);
    }
    Z_Free(m->vertexes);
    m->vertexes = all;
    m->numvertexes = orgVerts + newVerts;
}

static void LoadZDBSP(Map *m, Reader &r)
{
    ReadVertices(m, r, false);

    // subsectors
    Uint32 numsubs = r.U32();
    if (r.bad || numsubs == 0 || !r.HaveRecords(numsubs, 4))
        BadNodes("bad subsectors");
    m->numsubsectors = numsubs;
    m->subsectors = (subsector_t *)Z_Malloc(numsubs * sizeof(subsector_t), PU_LEVEL, 0);
    memset(m->subsectors, 0, numsubs * sizeof(subsector_t));
    Uint32 curr = 0;
    for (Uint32 i = 0; i < numsubs; i++)
    {
        Uint32 n = r.U32();
        m->subsectors[i].first_seg = curr;
        m->subsectors[i].num_segs = n;
        curr += n;
    }

    // segs
    Uint32 numsegs = r.U32();
    if (r.bad || numsegs != curr || !r.HaveRecords(numsegs, 11))
        BadNodes("bad number of segs");
    m->numsegs = numsegs;
    m->segs = (seg_t *)Z_Malloc(numsegs * sizeof(seg_t), PU_LEVEL, 0);
    memset(m->segs, 0, numsegs * sizeof(seg_t));
    for (Uint32 i = 0; i < numsegs; i++)
    {
        seg_t *seg = &m->segs[i];
        Uint32 v1 = r.U32(), v2 = r.U32();
        int linedef = r.U16();
        int side = r.U8();
        if (v1 >= Uint32(m->numvertexes) || v2 >= Uint32(m->numvertexes))
            BadNodes("seg with a bad vertex");
        seg->v1 = &m->vertexes[v1];
        seg->v2 = &m->vertexes[v2];
        SetupLineSeg(m, seg, linedef, side);
        // angle and offset are not stored
        SetupSegGeometry(seg);
        seg->offset = SegOffset(seg->v1, side ? seg->linedef->v2 : seg->linedef->v1);
    }

    // nodes
    Uint32 numnodes = r.U32();
    if (r.bad || !r.HaveRecords(numnodes, 32))
        BadNodes("truncated nodes");
    m->numnodes = numnodes;
    m->nodes = (node_t *)Z_Malloc(numnodes * sizeof(node_t) + 1, PU_LEVEL, 0);
    for (Uint32 i = 0; i < numnodes; i++)
        ReadNode16(r, &m->nodes[i]);
    if (r.bad)
        BadNodes("truncated nodes");
    CheckChildren(m, m->nodes, m->numnodes, m->numsubsectors);
}

// ZDoom GL nodes.  The segs only store their start vertex, the end is the start of the next seg of
// the subsector (the last one closes the loop).  They are converted to the GL v5 seg format.
static void LoadZGL(Map *m, Reader &r, node_format_e format)
{
    const bool wide_linedef = format == NF_XGL2 || format == NF_ZGL2 || format == NF_XGL3 ||
                              format == NF_ZGL3;
    const bool wide_nodes = format == NF_XGL3 || format == NF_ZGL3;

    ReadVertices(m, r, true);
    const Uint32 orgVerts = m->numvertexes;

    Uint32 numsubs = r.U32();
    if (r.bad || numsubs == 0 || !r.HaveRecords(numsubs, 4))
        BadNodes("bad subsectors");
    m->numsubsectors = numsubs;
    m->subsectors = (subsector_t *)Z_Malloc(numsubs * sizeof(subsector_t), PU_LEVEL, 0);
    memset(m->subsectors, 0, numsubs * sizeof(subsector_t));
    Uint32 curr = 0;
    for (Uint32 i = 0; i < numsubs; i++)
    {
        Uint32 n = r.U32();
        m->subsectors[i].first_seg = curr;
        m->subsectors[i].num_segs = n;
        curr += n;
    }
    m->numglsubsectors = numsubs;
    m->glsubsectors = m->subsectors;

    Uint32 numsegs = r.U32();
    const size_t segsize = wide_linedef ? 13 : 11;
    if (r.bad || numsegs != curr || !r.HaveRecords(numsegs, segsize))
        BadNodes("bad number of segs");

    struct xseg_t
    {
        Uint32 v1, partner;
        Uint32 linedef;
        Uint8 side;
    };
    xseg_t *xs = (xseg_t *)malloc((numsegs + 1) * sizeof(xseg_t));
    mapgl5seg_t *buf = (mapgl5seg_t *)malloc((numsegs + 1) * sizeof(mapgl5seg_t));
    if (!xs || !buf)
    {
        free(xs);
        free(buf);
        BadNodes("out of memory");
    }
    for (Uint32 i = 0; i < numsegs; i++)
    {
        xs[i].v1 = r.U32();
        xs[i].partner = r.U32();
        xs[i].linedef = wide_linedef ? r.U32() : r.U16();
        xs[i].side = r.U8();
        if (!wide_linedef && xs[i].linedef == 0xFFFF)
            xs[i].linedef = 0xFFFFFFFF; // miniseg
    }

    // convert to GL v5 segs: both vertices, new vertices are marked
    const Uint32 totalVerts = orgVerts + m->numglvertexes;
    for (Uint32 si = 0; si < numsubs; si++)
    {
        const subsector_t &ss = m->subsectors[si];
        for (Uint32 k = 0; k < ss.num_segs; k++)
        {
            const Uint32 i = ss.first_seg + k;
            const Uint32 next = ss.first_seg + ((k + 1) % ss.num_segs);
            Uint32 v[2] = {xs[i].v1, xs[next].v1};
            for (int e = 0; e < 2; e++)
            {
                if (v[e] >= totalVerts)
                {
                    free(xs);
                    free(buf);
                    BadNodes("seg with a bad vertex");
                }
                if (v[e] >= orgVerts)
                    v[e] = (v[e] - orgVerts) | VERT_IS_GL_V5;
            }
            // GL v5 segs have 16-bit linedefs, 0xFFFF is a miniseg
            Uint32 ld = xs[i].linedef;
            if (ld != 0xFFFFFFFF && ld >= 0xFFFF)
            {
                free(xs);
                free(buf);
                BadNodes("linedef number too large");
            }
            if (xs[i].partner != 0xFFFFFFFF && xs[i].partner >= numsegs)
            {
                free(xs);
                free(buf);
                BadNodes("seg with a bad partner");
            }
            buf[i].start_vertex = LONG(v[0]);
            buf[i].end_vertex = LONG(v[1]);
            buf[i].linedef = SHORT(Uint16(ld == 0xFFFFFFFF ? 0xFFFF : ld));
            buf[i].side = SHORT(Uint16(xs[i].side ? 1 : 0));
            buf[i].partner_seg = LONG(xs[i].partner);
            if (ld != 0xFFFFFFFF &&
                (ld >= Uint32(m->numlines) || !m->lines[ld].sideptr[xs[i].side ? 1 : 0]))
            {
                free(xs);
                free(buf);
                BadNodes("seg with a bad linedef or side");
            }
        }
    }
    m->LoadGLSegsData((byte *)buf, numsegs * sizeof(mapgl5seg_t), 5);
    free(xs);
    free(buf);

    Uint32 numnodes = r.U32();
    if (r.bad || !r.HaveRecords(numnodes, wide_nodes ? 40 : 32))
        BadNodes("truncated nodes");
    m->numnodes = numnodes;
    m->nodes = (node_t *)Z_Malloc(numnodes * sizeof(node_t) + 1, PU_LEVEL, 0);
    for (Uint32 i = 0; i < numnodes; i++)
    {
        node_t *no = &m->nodes[i];
        if (wide_nodes)
        {
            no->x.setvalue(r.S32());
            no->y.setvalue(r.S32());
            no->dx.setvalue(r.S32());
            no->dy.setvalue(r.S32());
            for (int j = 0; j < 2; j++)
                for (int k = 0; k < 4; k++)
                    no->bbox[j].box[k] = r.S16();
            for (int j = 0; j < 2; j++)
                no->children[j] = r.U32();
        }
        else
            ReadNode16(r, no);
    }
    if (r.bad)
        BadNodes("truncated nodes");
    CheckChildren(m, m->nodes, m->numnodes, m->numsubsectors);
    m->numglnodes = m->numnodes;
    m->glnodes = m->nodes;
}

// ---- DeepBSP lumps -------------------------------------------------------------------------------

static void LoadDeepBSPLumps(Map *m, int lump_segs, int lump_ssectors, const byte *nodedata, int nodelen)
{
    // subsectors
    {
        const int len = fc.LumpLength(lump_ssectors);
        m->numsubsectors = len / sizeof(deepsubsector_t);
        m->subsectors =
            (subsector_t *)Z_Malloc(m->numsubsectors * sizeof(subsector_t) + 1, PU_LEVEL, 0);
        memset(m->subsectors, 0, m->numsubsectors * sizeof(subsector_t));
        byte *data = (byte *)fc.CacheLumpNum(lump_ssectors, PU_STATIC);
        const deepsubsector_t *in = (const deepsubsector_t *)data;
        for (int i = 0; i < m->numsubsectors; i++)
        {
            m->subsectors[i].num_segs = SHORT(in[i].num_segs);
            m->subsectors[i].first_seg = LONG(in[i].firstseg);
        }
        Z_Free(data);
    }

    // segs
    {
        const int len = fc.LumpLength(lump_segs);
        m->numsegs = len / sizeof(deepseg_t);
        m->segs = (seg_t *)Z_Malloc(m->numsegs * sizeof(seg_t) + 1, PU_LEVEL, 0);
        memset(m->segs, 0, m->numsegs * sizeof(seg_t));
        byte *data = (byte *)fc.CacheLumpNum(lump_segs, PU_STATIC);
        const deepseg_t *in = (const deepseg_t *)data;
        for (int i = 0; i < m->numsegs; i++)
        {
            seg_t *seg = &m->segs[i];
            Uint32 v1 = LONG(in[i].v1), v2 = LONG(in[i].v2);
            if (v1 >= Uint32(m->numvertexes) || v2 >= Uint32(m->numvertexes))
                BadNodes("seg with a bad vertex");
            seg->v1 = &m->vertexes[v1];
            seg->v2 = &m->vertexes[v2];
            SetupLineSeg(m, seg, SHORT(in[i].linedef), SHORT(in[i].side));
            seg->angle = SHORT(in[i].angle) << 16;
            seg->offset = fixed_t(int(SHORT(in[i].offset)));
            float dx = (seg->v2->x - seg->v1->x).Float();
            float dy = (seg->v2->y - seg->v1->y).Float();
            seg->length = sqrt(dx * dx + dy * dy);
        }
        Z_Free(data);
    }

    // nodes, after the 8 byte header
    Reader r(nodedata + 8, nodelen - 8);
    Uint32 numnodes = (nodelen - 8) / 32;
    m->numnodes = numnodes;
    m->nodes = (node_t *)Z_Malloc(numnodes * sizeof(node_t) + 1, PU_LEVEL, 0);
    for (Uint32 i = 0; i < numnodes; i++)
        ReadNode16(r, &m->nodes[i]);
    if (r.bad)
        BadNodes("truncated nodes");
    CheckChildren(m, m->nodes, m->numnodes, m->numsubsectors);
}

// ZDBSP writes the extended GL nodes into the SSECTORS lump of the map, the extended normal nodes into
// the NODES lump.  With both, the GL nodes are used (like the ones of a GL_ lump).
Map::ext_nodes_e Map::LoadExtendedNodes(int maplump)
{
    int lump = maplump + LUMP_SSECTORS;
    int len = fc.LumpLength(lump);
    byte *lumpdata = (byte *)fc.CacheLumpNum(lump, PU_STATIC);
    node_format_e format = DetectFormat(lumpdata, len);
    if (!IsGL(format))
    {
        Z_Free(lumpdata);
        lump = maplump + LUMP_NODES;
        len = fc.LumpLength(lump);
        lumpdata = (byte *)fc.CacheLumpNum(lump, PU_STATIC);
        format = DetectFormat(lumpdata, len);
    }
    if (format == NF_NONE)
    {
        Z_Free(lumpdata);
        return EXT_NODES_NONE;
    }

    if (format == NF_DEEPBSP)
    {
        CONS_Printf(" Map has DeepBSP nodes.\n");
        LoadDeepBSPLumps(this, maplump + LUMP_SEGS, maplump + LUMP_SSECTORS, lumpdata, len);
        Z_Free(lumpdata);
        return EXT_NODES_BSP;
    }

    byte *inflated = NULL;
    const byte *body;
    int bodylen;
    if (IsCompressed(format))
    {
        int outsize = 0;
        inflated = Inflate(lumpdata, len, outsize);
        if (!inflated)
            BadNodes("could not decompress the nodes");
        body = inflated;
        bodylen = outsize;
    }
    else
    {
        body = lumpdata + 4;
        bodylen = len - 4;
    }

    Reader r(body, bodylen);
    if (IsGL(format))
    {
        CONS_Printf(" Map has ZDoom extended GL nodes.\n");
        LoadZGL(this, r, format);
    }
    else
    {
        CONS_Printf(" Map has ZDBSP nodes%s.\n", IsCompressed(format) ? " (compressed)" : "");
        LoadZDBSP(this, r);
    }

    free(inflated);
    Z_Free(lumpdata);
    return IsGL(format) ? EXT_NODES_GL : EXT_NODES_BSP;
}

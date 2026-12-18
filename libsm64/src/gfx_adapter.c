#include <stdlib.h>
#include <string.h>

#include "libsm64.h"
#include "decomp/engine/math_util.h"
#include "decomp/engine/guMtxF2L.h"
#include "gfx_adapter.h"
#include "gfx_adapter_commands.h"
#include "load_tex_data.h"
#include "decomp/mario/model.inc.h"

static Mat4 s_curMatrix;
static float s_curColor[3];
// SM64-Odyssey: colours for Mario's parts (sm64_set_mario_palette; slots as mario_light_slot), when s_paletteOn
static float s_palette[7][3];
static int s_paletteOn;

static uint16_t s_scaleS, s_scaleT, s_uls, s_ult;
static int s_textureOn, s_textureIndex;
static float s_texWidth;
static float s_texHeight;

static struct SM64MarioGeometryBuffers *s_outBuffers;

static float *s_trianglePtr;
static float *s_colorPtr;
static float *s_normalPtr;
static float *s_uvPtr;

static void mtxf_mul_vec3f_x(Mat4 mtx, Vec3f b, float w, Vec3f out)
{
    out[0] = b[0] * mtx[0][0] + b[1] * mtx[1][0] + b[2] * mtx[2][0] + w * mtx[3][0];
    out[1] = b[0] * mtx[0][1] + b[1] * mtx[1][1] + b[2] * mtx[2][1] + w * mtx[3][1];
    out[2] = b[0] * mtx[0][2] + b[1] * mtx[1][2] + b[2] * mtx[2][2] + w * mtx[3][2];
}

// SM64-Odyssey: a triangle's texture coordinates in its texture (0..1 across it; outside: beyond the edge)
static void texture_uv( float *out, short tc[] )
{
    out[0] = (float)((tc[0] * s_scaleS >> 16) - 8*s_uls) / 32.0f / s_texWidth;
    out[1] = (float)((tc[1] * s_scaleT >> 16) - 8*s_ult) / 32.0f / s_texHeight;
}

struct ClipVert { float p[3], n[3], uv[2]; };

static void emit_triangle( const struct ClipVert *a, const struct ClipVert *b, const struct ClipVert *c )
{
    if( s_outBuffers->numTrianglesUsed >= SM64_GEO_MAX_TRIANGLES )
        return;
    const struct ClipVert *v[3] = { a, b, c };
    for( int k = 0; k < 3; k++ )
    {
        memcpy( s_trianglePtr, v[k]->p, sizeof( v[k]->p ) ); s_trianglePtr += 3;
        memcpy( s_normalPtr, v[k]->n, sizeof( v[k]->n ) );
        vec3f_normalize( s_normalPtr ); s_normalPtr += 3;
        *s_colorPtr++ = s_curColor[0];
        *s_colorPtr++ = s_curColor[1];
        *s_colorPtr++ = s_curColor[2];
        if( s_textureOn )
        {
            // within the texture's own cell of the atlas (the N64's clamp; metal Mario's texgen coordinates run
            // anywhere, which would read as another texture: the host tells textures apart by the cell)
            // (in texels of the 64 x 64 cell, half a texel in from the edges: the cell's other texels aren't this texture)
            float u = v[k]->uv[0] * s_texWidth, t = v[k]->uv[1] * s_texHeight;
            u = !(u >= 0.5f) ? 0.5f : u > s_texWidth - 0.5f ? s_texWidth - 0.5f : u;
            t = !(t >= 0.5f) ? 0.5f : t > s_texHeight - 0.5f ? s_texHeight - 0.5f : t;
            u /= 64.0f;
            t /= 64.0f;
            *s_uvPtr++ = u / (float)NUM_USED_TEXTURES + (float)s_textureIndex / (float)NUM_USED_TEXTURES;
            *s_uvPtr++ = t;
        }
        else
        {
            *s_uvPtr++ = 1.0f;
            *s_uvPtr++ = 1.0f;
        }
    }
    s_outBuffers->numTrianglesUsed++;
}

static void lerp_vert( struct ClipVert *out, const struct ClipVert *a, const struct ClipVert *b, float t )
{
    for( int k = 0; k < 3; k++ ) out->p[k] = a->p[k] + (b->p[k] - a->p[k]) * t;
    for( int k = 0; k < 3; k++ ) out->n[k] = a->n[k] + (b->n[k] - a->n[k]) * t;
    for( int k = 0; k < 2; k++ ) out->uv[k] = a->uv[k] + (b->uv[k] - a->uv[k]) * t;
}

#define CLIP_MAX_VERTS 12
#define CLIP_MAX_POLYS 9

struct ClipPoly { int n; struct ClipVert v[CLIP_MAX_VERTS]; };

// splits a polygon along uv[axis] == edge: below (or on) it into lo, above into hi (either may end up empty)
static void split_poly( const struct ClipPoly *in, int axis, float edge, struct ClipPoly *lo, struct ClipPoly *hi )
{
    lo->n = hi->n = 0;
    for( int i = 0; i < in->n; i++ )
    {
        const struct ClipVert *a = &in->v[i], *b = &in->v[(i + 1) % in->n];
        float da = a->uv[axis] - edge, db = b->uv[axis] - edge;
        if( da <= 0.0f && lo->n < CLIP_MAX_VERTS ) lo->v[lo->n++] = *a;
        if( da >= 0.0f && hi->n < CLIP_MAX_VERTS ) hi->v[hi->n++] = *a;
        if( (da < 0.0f && db > 0.0f) || (da > 0.0f && db < 0.0f) )
        {
            struct ClipVert m;
            lerp_vert( &m, a, b, da / (da - db) );
            m.uv[axis] = edge;
            if( lo->n < CLIP_MAX_VERTS ) lo->v[lo->n++] = m;
            if( hi->n < CLIP_MAX_VERTS ) hi->v[hi->n++] = m;
        }
    }
    if( lo->n < 3 ) lo->n = 0;
    if( hi->n < 3 ) hi->n = 0;
}

// SM64-Odyssey: the N64 clamps texture coordinates per pixel (G_TX_CLAMP: past the edge, the edge texel). Clamping
// the vertices instead squeezes the whole texture into the part of the triangle that should hold it, stretching it
// (the face: the eyes' coordinates run far past their 32 texels). A textured triangle that crosses the texture's
// edges is cut along them: each piece then lies inside the texture, or past one edge where its clamped coordinates
// are exactly the N64's
static void emit_clamped( const struct ClipVert *tri )
{
    int cross = 0;
    if( s_textureOn && s_textureIndex > 0 )               // not the metal texture (texgen coordinates)
        for( int axis = 0; axis < 2; axis++ )
            for( int e = 0; e < 2; e++ )
            {
                int below = 0, above = 0;
                for( int k = 0; k < 3; k++ )
                {
                    below |= tri[k].uv[axis] < (float)e;
                    above |= tri[k].uv[axis] > (float)e;
                }
                cross |= below && above;
            }
    if( !cross )
    {
        emit_triangle( &tri[0], &tri[1], &tri[2] );
        return;
    }
    static struct ClipPoly polys[CLIP_MAX_POLYS], next[CLIP_MAX_POLYS];
    int count = 1;
    polys[0].n = 3;
    memcpy( polys[0].v, tri, 3 * sizeof( struct ClipVert ) );
    for( int axis = 0; axis < 2; axis++ )
        for( int e = 0; e < 2; e++ )
        {
            int out = 0;
            for( int i = 0; i < count; i++ )
            {
                struct ClipPoly lo, hi;
                split_poly( &polys[i], axis, (float)e, &lo, &hi );
                if( lo.n && out < CLIP_MAX_POLYS ) next[out++] = lo;
                if( hi.n && out < CLIP_MAX_POLYS ) next[out++] = hi;
            }
            memcpy( polys, next, out * sizeof( struct ClipPoly ) );
            count = out;
        }
    for( int i = 0; i < count; i++ )
        for( int k = 1; k + 1 < polys[i].n; k++ )
            emit_triangle( &polys[i].v[0], &polys[i].v[k], &polys[i].v[k + 1] );
}

static void process_display_list( void *dl )
{
    intptr_t *ptr = (intptr_t *)dl;
    Vtx *vdata = NULL;

    for( ;; )
    {
        switch( *ptr++ )
        {
            case GFXCMD_VertexData: 
            {
                UNUSED intptr_t v = *ptr++;
                UNUSED intptr_t n = *ptr++;
                UNUSED intptr_t v0 = *ptr++;
                vdata = (Vtx*)v;
                break;
            }

            case GFXCMD_Triangle:
            {
                intptr_t v00 = *ptr++;
                intptr_t v01 = *ptr++;
                intptr_t v02 = *ptr++;
                UNUSED intptr_t flag0 = *ptr++;

                float x0 = vdata[v00].v.ob[0], y0 = vdata[v00].v.ob[1], z0 = vdata[v00].v.ob[2];
                float x1 = vdata[v01].v.ob[0], y1 = vdata[v01].v.ob[1], z1 = vdata[v01].v.ob[2];
                float x2 = vdata[v02].v.ob[0], y2 = vdata[v02].v.ob[1], z2 = vdata[v02].v.ob[2];
                Vec3f p0 = { (float)x0, (float)y0, (float)z0 };
                Vec3f p1 = { (float)x1, (float)y1, (float)z1 };
                Vec3f p2 = { (float)x2, (float)y2, (float)z2 };

                signed char nx0 = vdata[v00].n.n[0], ny0 = vdata[v00].n.n[1], nz0 = vdata[v00].n.n[2];
                signed char nx1 = vdata[v01].n.n[0], ny1 = vdata[v01].n.n[1], nz1 = vdata[v01].n.n[2];
                signed char nx2 = vdata[v02].n.n[0], ny2 = vdata[v02].n.n[1], nz2 = vdata[v02].n.n[2];
                Vec3f n0 = { ((float)nx0) / 128.0f, ((float)ny0) / 128.0f, ((float)nz0) / 128.0f };
                Vec3f n1 = { ((float)nx1) / 128.0f, ((float)ny1) / 128.0f, ((float)nz1) / 128.0f };
                Vec3f n2 = { ((float)nx2) / 128.0f, ((float)ny2) / 128.0f, ((float)nz2) / 128.0f };

                struct ClipVert tri[3];
                Vec3f *ps[3] = { &p0, &p1, &p2 }, *ns[3] = { &n0, &n1, &n2 };
                intptr_t vi[3] = { v00, v01, v02 };
                for( int k = 0; k < 3; k++ )
                {
                    mtxf_mul_vec3f_x( s_curMatrix, *ps[k], 1.0f, tri[k].p );
                    // TODO normals arent correct under non-uniform scale. multiply by inverse/transpose
                    mtxf_mul_vec3f_x( s_curMatrix, *ns[k], 0.0f, tri[k].n );
                    vec3f_normalize( tri[k].n );
                    if( s_textureOn )
                        texture_uv( tri[k].uv, vdata[vi[k]].v.tc );
                }
                emit_clamped( tri );

                s_outBuffers->numTrianglesUsed = (uint16_t)((s_trianglePtr - s_outBuffers->position) / 9);

                break;
            }

            case GFXCMD_Light:
            {
                intptr_t l = *ptr++;
                intptr_t n = *ptr++;

                if( n == 1 )
                {
                    Light *data = (Light*)l;
                    int slot = s_paletteOn ? mario_light_slot( data ) : -1;
                    if( slot >= 0 )
                    {
                        s_curColor[0] = s_palette[slot][0];
                        s_curColor[1] = s_palette[slot][1];
                        s_curColor[2] = s_palette[slot][2];
                    }
                    else
                    {
                        s_curColor[0] = (float)data->l.col[0] / 255.0f;
                        s_curColor[1] = (float)data->l.col[1] / 255.0f;
                        s_curColor[2] = (float)data->l.col[2] / 255.0f;
                    }
                }
                
                break;
            }

            case GFXCMD_Texture:
            {
                intptr_t s = *ptr++;
                intptr_t t = *ptr++;
                intptr_t on = *ptr++;

                s_scaleS = (uint16_t)s;
                s_scaleT = (uint16_t)t;
                s_textureOn = (int)on;

                break;
            }

            case GFXCMD_SetTextureImage:
            {
                intptr_t i = *ptr++;
                // SM64-Odyssey: the metal wings aren't in the atlas (their ids are placeholders, -99 and -98): the
                // plain wings stand in (the host keeps the wings unmetalled)
                if (i == mario_texture_metal_wings_half_1) i = mario_texture_wings_half_1;
                else if (i == mario_texture_metal_wings_half_2) i = mario_texture_wings_half_2;

                s_textureIndex = (int)i;
                s_texWidth = mario_tex_widths[s_textureIndex];
                s_texHeight = mario_tex_heights[s_textureIndex];

                break;
            }

            case GFXCMD_SetTileSize:
            {
                intptr_t uls = *ptr++;
                intptr_t ult = *ptr++;
                ptr++; // lrs
                ptr++; // lrt

                s_uls = (uint16_t)uls;
                s_ult = (uint16_t)ult;
                
                break;
            }

            case GFXCMD_SubDisplayList:
            {
                intptr_t dl = *ptr++;
                process_display_list( (void*)dl );
                break;
            }

            case GFXCMD_EndDisplayList:
                goto break_top;
        }
    }

break_top:
    {}
}

void gSPMatrix( void *pkt, Mtx *m, uint8_t flags )
{
    guMtxL2F( s_curMatrix, m );
}

void gSPDisplayList( void *pkt, struct DisplayListNode *dl )
{
    process_display_list( (void*)dl );
}

void gfx_adapter_bind_output_buffers( struct SM64MarioGeometryBuffers *outBuffers )
{
    s_outBuffers = outBuffers;
    s_trianglePtr = s_outBuffers->position;
    s_colorPtr = s_outBuffers->color;
    s_normalPtr = s_outBuffers->normal;
    s_uvPtr = s_outBuffers->uv;
    s_outBuffers->numTrianglesUsed = 0;
}
void gfx_adapter_set_palette( const float (*colors)[3] )
{
    s_paletteOn = colors != NULL;
    if( colors )
        memcpy( s_palette, colors, sizeof( s_palette ) );
}

/* LD_PRELOAD hook for the 1.48.18 reference binary.
 *
 * The reference build has no framebuffer-dump flag. SDL_UpdateRect is the software
 * present. SDL_GL_SwapBuffers is the OpenGL present. When DL_FRAMEFILE and
 * DL_FRAMETIC are set, the first present whose leveltime equals that tic is written
 * as PPM and the process exits. DL_FRAMEGL=1 reads the GL back buffer (glReadPixels
 * before the swap, stored right-side up) and ignores the software present.
 *
 * DL_FAST=1 (set by compare_frames.py) turns SDL_Delay into a clock bump and advances
 * SDL_GetTicks by 1 ms per call, so the same tic is reached without sleeping. The
 * clock still steps in milliseconds, so a screen wipe runs its normal tic count.
 *
 * leveltime is not a dynamic symbol. It is resolved from the executable's symtab
 * plus the PIE load bias. No-op when the env vars are unset.
 */
#define _GNU_SOURCE
#include <SDL.h>
#include <dlfcn.h>
#include <elf.h>
#include <fcntl.h>
#include <link.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static uint32_t *leveltime_p;
static int target_tic = -1;
static const char *out_path;
static int fast;
static int framegl;
static int dumped;
static uint32_t fake_ms;

#define DL_GL_RGB 0x1907
#define DL_GL_UNSIGNED_BYTE 0x1401
#define DL_GL_PACK_ALIGNMENT 0x0D05
#define DL_GL_BACK 0x0405

static int bias_cb(struct dl_phdr_info *info, size_t size, void *data)
{
    (void)size;
    uintptr_t *bias = (uintptr_t *)data;
    const char *name = info->dlpi_name;
    if (!name || !name[0] || strstr(name, "doomlegacy"))
    {
        *bias = (uintptr_t)info->dlpi_addr;
        return 1;
    }
    return 0;
}

static void *find_sym(const char *want)
{
    int fd = open("/proc/self/exe", O_RDONLY);
    if (fd < 0)
        return NULL;
    Elf64_Ehdr eh;
    if (read(fd, &eh, sizeof eh) != (ssize_t)sizeof eh || memcmp(eh.e_ident, ELFMAG, SELFMAG) != 0)
    {
        close(fd);
        return NULL;
    }
    Elf64_Shdr *sh = (Elf64_Shdr *)calloc(eh.e_shnum, sizeof(Elf64_Shdr));
    if (!sh)
    {
        close(fd);
        return NULL;
    }
    if (lseek(fd, (off_t)eh.e_shoff, SEEK_SET) < 0 ||
        read(fd, sh, eh.e_shnum * sizeof(Elf64_Shdr)) != (ssize_t)(eh.e_shnum * sizeof(Elf64_Shdr)))
    {
        free(sh);
        close(fd);
        return NULL;
    }
    uintptr_t value = 0;
    int found = 0;
    for (int i = 0; i < eh.e_shnum && !found; i++)
    {
        if (sh[i].sh_type != SHT_SYMTAB)
            continue;
        Elf64_Shdr *strh = &sh[sh[i].sh_link];
        char *str = (char *)malloc(strh->sh_size ? strh->sh_size : 1);
        int nsym = (int)(sh[i].sh_size / sizeof(Elf64_Sym));
        Elf64_Sym *sym = (Elf64_Sym *)malloc(sh[i].sh_size ? sh[i].sh_size : 1);
        if (!str || !sym)
        {
            free(str);
            free(sym);
            break;
        }
        if (lseek(fd, (off_t)strh->sh_offset, SEEK_SET) < 0 ||
            read(fd, str, strh->sh_size) != (ssize_t)strh->sh_size ||
            lseek(fd, (off_t)sh[i].sh_offset, SEEK_SET) < 0 ||
            read(fd, sym, sh[i].sh_size) != (ssize_t)sh[i].sh_size)
        {
            free(str);
            free(sym);
            break;
        }
        for (int s = 0; s < nsym; s++)
        {
            if (!sym[s].st_name || sym[s].st_shndx == SHN_UNDEF)
                continue;
            if (sym[s].st_name >= strh->sh_size)
                continue;
            if (strcmp(str + sym[s].st_name, want) == 0)
            {
                value = (uintptr_t)sym[s].st_value;
                found = 1;
                break;
            }
        }
        free(str);
        free(sym);
    }
    free(sh);
    close(fd);
    if (!found)
        return NULL;
    uintptr_t bias = 0;
    dl_iterate_phdr(bias_cb, &bias);
    return (void *)(bias + value);
}

static void init_once(void)
{
    static int ready = 0;
    if (ready)
        return;
    ready = 1;
    out_path = getenv("DL_FRAMEFILE");
    const char *t = getenv("DL_FRAMETIC");
    if (t)
        target_tic = atoi(t);
    fast = getenv("DL_FAST") != NULL;
    framegl = getenv("DL_FRAMEGL") != NULL;
    if (out_path && target_tic >= 0)
        leveltime_p = (uint32_t *)find_sym("leveltime");
}

static void dump_gl(uint32_t tic)
{
    typedef void (*rp_fn)(int, int, int, int, unsigned, unsigned, void *);
    typedef void (*rb_fn)(unsigned);
    typedef void (*ps_fn)(unsigned, int);
    typedef SDL_Surface *(*gvs_fn)(void);
    rp_fn ReadPixels = (rp_fn)dlsym(RTLD_DEFAULT, "glReadPixels");
    rb_fn ReadBuffer = (rb_fn)dlsym(RTLD_DEFAULT, "glReadBuffer");
    ps_fn PixelStorei = (ps_fn)dlsym(RTLD_DEFAULT, "glPixelStorei");
    gvs_fn GetVideoSurface = (gvs_fn)dlsym(RTLD_DEFAULT, "SDL_GetVideoSurface");
    if (!ReadPixels || !GetVideoSurface)
        return;
    SDL_Surface *s = GetVideoSurface();
    if (!s || s->w <= 0 || s->h <= 0)
        return;
    int w = s->w, h = s->h;
    if (ReadBuffer)
        ReadBuffer(DL_GL_BACK);
    if (PixelStorei)
        PixelStorei(DL_GL_PACK_ALIGNMENT, 1);
    unsigned char *px = (unsigned char *)malloc((size_t)w * (size_t)h * 3);
    if (!px)
        return;
    ReadPixels(0, 0, w, h, DL_GL_RGB, DL_GL_UNSIGNED_BYTE, px);
    FILE *f = fopen(out_path, "wb");
    if (!f)
    {
        free(px);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    int ok = 1;
    size_t stride = (size_t)w * 3;
    for (int y = h - 1; y >= 0 && ok; y--)
        ok = fwrite(px + (size_t)y * stride, 1, stride, f) == stride;
    fclose(f);
    free(px);
    if (!ok)
        return;
    char meta[512];
    snprintf(meta, sizeof meta, "%s.meta", out_path);
    FILE *m = fopen(meta, "w");
    if (m)
    {
        fprintf(m, "tic %u\nw %d\nh %d\nbpp 24\n", tic, w, h);
        fclose(m);
    }
    fprintf(stderr, "framehook: %s tic %u %dx%d gl\n", out_path, tic, w, h);
    fflush(stderr);
    dumped = 1;
    _exit(0);
}

void SDL_GL_SwapBuffers(void)
{
    static void (*real)(void);
    if (!real)
        real = (void (*)(void))dlsym(RTLD_NEXT, "SDL_GL_SwapBuffers");
    init_once();
    if (framegl && !dumped && leveltime_p && target_tic >= 0 && out_path)
    {
        uint32_t tic = *leveltime_p;
        if (getenv("DL_FRAMELOG"))
            fprintf(stderr, "framehook: swap leveltime %u\n", tic);
        if ((int)tic == target_tic)
            dump_gl(tic);
    }
    if (real)
        real();
}

static unsigned char expand(unsigned px, unsigned shift, unsigned loss)
{
    unsigned v = (px >> shift) << loss;
    if (loss && loss < 8)
        v |= v >> (8 - loss);
    return (unsigned char)(v & 255);
}

static void dump_surface(SDL_Surface *s, uint32_t tic)
{
    if (SDL_MUSTLOCK(s) && SDL_LockSurface(s) != 0)
        return;
    FILE *f = fopen(out_path, "wb");
    if (!f)
    {
        if (SDL_MUSTLOCK(s))
            SDL_UnlockSurface(s);
        return;
    }
    fprintf(f, "P6\n%d %d\n255\n", s->w, s->h);
    SDL_PixelFormat *fmt = s->format;
    int ok = 1;
    for (int y = 0; y < s->h && ok; y++)
    {
        unsigned char *row = (unsigned char *)s->pixels + (size_t)y * s->pitch;
        for (int x = 0; x < s->w; x++)
        {
            unsigned char rgb[3];
            if (fmt->BitsPerPixel == 8 && fmt->palette && fmt->palette->colors)
            {
                SDL_Color c = fmt->palette->colors[row[x]];
                rgb[0] = c.r;
                rgb[1] = c.g;
                rgb[2] = c.b;
            }
            else if (fmt->BytesPerPixel == 2)
            {
                unsigned px = ((unsigned short *)row)[x];
                rgb[0] = expand(px, fmt->Rshift, fmt->Rloss);
                rgb[1] = expand(px, fmt->Gshift, fmt->Gloss);
                rgb[2] = expand(px, fmt->Bshift, fmt->Bloss);
            }
            else if (fmt->BytesPerPixel == 3)
            {
                unsigned char *p = row + x * 3;
                unsigned px = p[0] | (p[1] << 8) | (p[2] << 16);
                rgb[0] = expand(px, fmt->Rshift, fmt->Rloss);
                rgb[1] = expand(px, fmt->Gshift, fmt->Gloss);
                rgb[2] = expand(px, fmt->Bshift, fmt->Bloss);
            }
            else if (fmt->BytesPerPixel == 4)
            {
                unsigned px = ((unsigned *)row)[x];
                rgb[0] = expand(px, fmt->Rshift, fmt->Rloss);
                rgb[1] = expand(px, fmt->Gshift, fmt->Gloss);
                rgb[2] = expand(px, fmt->Bshift, fmt->Bloss);
            }
            else
            {
                ok = 0;
                break;
            }
            if (fwrite(rgb, 1, 3, f) != 3)
                ok = 0;
        }
    }
    fclose(f);
    if (SDL_MUSTLOCK(s))
        SDL_UnlockSurface(s);
    if (!ok)
        return;
    char meta[512];
    snprintf(meta, sizeof meta, "%s.meta", out_path);
    FILE *m = fopen(meta, "w");
    if (m)
    {
        fprintf(m, "tic %u\nw %d\nh %d\nbpp %u\n", tic, s->w, s->h, (unsigned)fmt->BitsPerPixel);
        fclose(m);
    }
    fprintf(stderr, "framehook: %s tic %u %dx%d bpp %u\n", out_path, tic, s->w, s->h,
            (unsigned)fmt->BitsPerPixel);
    fflush(stderr);
    dumped = 1;
    _exit(0);
}

void SDL_UpdateRect(SDL_Surface *screen, Sint32 x, Sint32 y, Uint32 w, Uint32 h)
{
    static void (*real)(SDL_Surface *, Sint32, Sint32, Uint32, Uint32);
    if (!real)
        real = (void (*)(SDL_Surface *, Sint32, Sint32, Uint32, Uint32))dlsym(RTLD_NEXT, "SDL_UpdateRect");
    real(screen, x, y, w, h);
    init_once();
    if (framegl || dumped || !leveltime_p || target_tic < 0 || !out_path)
        return;
    uint32_t tic = *leveltime_p;
    if (getenv("DL_FRAMELOG"))
        fprintf(stderr, "framehook: present leveltime %u\n", tic);
    if ((int)tic != target_tic)
        return;
    /* w=0,h=0 is SDL's "whole surface". Skip partial blits. */
    if (!((w == 0 && h == 0) || ((int)w >= screen->w && (int)h >= screen->h)))
        return;
    if (!screen->pixels || screen->w <= 0 || screen->h <= 0)
        return;
    dump_surface(screen, tic);
}

Uint32 SDL_GetTicks(void)
{
    static Uint32 (*real)(void);
    if (!real)
        real = (Uint32(*)(void))dlsym(RTLD_NEXT, "SDL_GetTicks");
    init_once();
    if (!fast)
        return real();
    return fake_ms += 1;
}

void SDL_Delay(Uint32 ms)
{
    static void (*real)(Uint32);
    if (!real)
        real = (void (*)(Uint32))dlsym(RTLD_NEXT, "SDL_Delay");
    init_once();
    if (!fast)
    {
        real(ms);
        return;
    }
    fake_ms += ms ? ms : 1;
}

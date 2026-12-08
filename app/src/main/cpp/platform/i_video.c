/* Video + input for Android (replaces the X11 i_video.c).
 * DOOM draws 320x200 8-bit into screens[0]; here it is converted with the
 * current palette to RGBA8888 and written to an ANativeWindow whose buffer
 * geometry is 320x200 (the system scales it to the SurfaceView). */
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "doomdef.h"
#include "doomstat.h"
#include "d_event.h"
#include "d_main.h"
#include "i_system.h"
#include "i_video.h"
#include "v_video.h"
#include "android_glue.h"

static uint32_t palette32[256];

void I_InitGraphics (void)
{
    int i;
    for (i = 0; i < 256; i++)
        palette32[i] = 0xFF000000u;
    /* screens[0] is allocated by V_Init (called from D_DoomMain). */
}

void I_ShutdownGraphics (void)
{
}

void I_SetPalette (byte* palette)
{
    int i;
    uint32_t r, g, b;

    for (i = 0; i < 256; i++)
    {
        r = gammatable[usegamma][*palette++];
        g = gammatable[usegamma][*palette++];
        b = gammatable[usegamma][*palette++];
        /* Little-endian memory order R,G,B,A == AABBGGRR as uint32 */
        palette32[i] = 0xFF000000u | (b << 16) | (g << 8) | r;
    }
}

void I_UpdateNoBlit (void)
{
}

void I_StartFrame (void)
{
}

void I_FinishUpdate (void)
{
    unsigned int *pix;
    int stride, x, y;
    const byte *src;

    Glue_WaitIfPaused ();

    if (!Glue_LockFrame (&pix, &stride))
        return;

    src = screens[0];
    for (y = 0; y < SCREENHEIGHT; y++)
    {
        unsigned int *dst = pix + (size_t)y * stride;
        for (x = 0; x < SCREENWIDTH; x++)
            dst[x] = palette32[src[x]];
        src += SCREENWIDTH;
    }
    Glue_UnlockFrame ();
}

void I_ReadScreen (byte* scr)
{
    memcpy (scr, screens[0], SCREENWIDTH*SCREENHEIGHT);
}

/* Drain the touch/keys queue filled by the Java UI and post DOOM events. */
void I_StartTic (void)
{
    int a, b, type;
    int lookx = 0, looky = 0;
    event_t ev;

    while ((type = Glue_PollInput (&a, &b)) != GLUE_EV_NONE)
    {
        if (type == GLUE_EV_KEY)
        {
            ev.type = b ? ev_keydown : ev_keyup;
            ev.data1 = a;
            ev.data2 = ev.data3 = 0;
            D_PostEvent (&ev);
        }
        else if (type == GLUE_EV_LOOK)
        {
            lookx += a;
            looky += b;
        }
    }

    /* One accumulated mouse event per frame; ignored while the menu is open
     * (DOOM would otherwise use mouse movement to move the menu cursor). */
    if ((lookx || looky) && !menuactive)
    {
        ev.type = ev_mouse;
        ev.data1 = 0;
        ev.data2 = lookx;
        ev.data3 = 0;      /* vertical look does not exist in DOOM */
        D_PostEvent (&ev);
    }
}

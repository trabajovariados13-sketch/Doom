/* System interface for Android (replaces the original i_system.c). */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>

#include "doomdef.h"
#include "m_misc.h"
#include "i_video.h"
#include "i_sound.h"
#include "d_net.h"
#include "g_game.h"
#include "i_system.h"
#include "android_glue.h"

int mb_used = 32;   /* zone memory in MB (original: 6). The defaults table can
                       overwrite this variable, so I_ZoneBase uses ZONE_MB. */
#define ZONE_MB 32

void I_Tactile (int on, int off, int total)
{
    (void)on; (void)off; (void)total;
}

static ticcmd_t emptycmd;
ticcmd_t* I_BaseTiccmd (void)
{
    return &emptycmd;
}

int I_GetHeapSize (void)
{
    return ZONE_MB*1024*1024;
}

byte* I_ZoneBase (int *size)
{
    *size = ZONE_MB*1024*1024;
    return (byte *) malloc (*size);
}

/* Returns time in 1/35th second tics (TICRATE). Time spent with the app in
 * the background is subtracted so the game does not "catch up" on resume. */
int I_GetTime (void)
{
    struct timespec ts;
    static long long basens = -1;
    long long now;

    clock_gettime (CLOCK_MONOTONIC, &ts);
    now = (long long)ts.tv_sec * 1000000000LL + ts.tv_nsec - Glue_PausedNs ();
    if (basens < 0)
        basens = now;
    return (int)(((now - basens) * TICRATE) / 1000000000LL);
}

void I_Init (void)
{
    I_InitSound ();
}

void I_Quit (void)
{
    D_QuitNetGame ();
    I_ShutdownSound ();
    I_ShutdownMusic ();
    M_SaveDefaults ();
    I_ShutdownGraphics ();
    Glue_Exit ("", 0);
}

void I_WaitVBL (int count)
{
    usleep (count * (1000000/70));
}

void I_BeginRead (void) { }
void I_EndRead (void) { }

byte* I_AllocLow (int length)
{
    byte *mem = (byte *) malloc (length);
    memset (mem, 0, length);
    return mem;
}

extern boolean demorecording;

void I_Error (char *error, ...)
{
    char    msg[512];
    va_list argptr;

    va_start (argptr, error);
    vsnprintf (msg, sizeof(msg), error, argptr);
    va_end (argptr);

    fprintf (stderr, "Error: %s\n", msg);
    fflush (stderr);

    if (demorecording)
        G_CheckDemoStatus ();

    D_QuitNetGame ();
    I_ShutdownGraphics ();

    Glue_Exit (msg, -1);
}

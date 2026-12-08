/* Android entry point: replaces main() of the original linuxdoom i_main.c */
#include "doomdef.h"
#include "m_argv.h"
#include "d_main.h"
#include "android_glue.h"

static char *android_argv[] = { "doom", NULL };

void Doom_Entry(void)
{
    myargc = 1;
    myargv = android_argv;
    D_DoomMain();
    /* D_DoomMain never returns; if it ever does, end cleanly. */
    Glue_Exit("", 0);
}

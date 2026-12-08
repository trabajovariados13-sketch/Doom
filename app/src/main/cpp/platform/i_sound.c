/* Sound for Android (replaces the OSS /dev/dsp i_sound.c).
 * The original DOOM software mixer is kept (8 channels, 11025 Hz, sfx are
 * the DMX lumps). Mixing now happens in the audio callback: it is mixed at
 * 11025 Hz and upsampled x4 (linear interpolation) to a 44100 Hz stream.
 * MUSIC IS NOT IMPLEMENTED (stubs): DOOM music is MUS/MIDI and needs a synth. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <pthread.h>

#include "z_zone.h"
#include "i_system.h"
#include "i_sound.h"
#include "m_argv.h"
#include "m_misc.h"
#include "w_wad.h"
#include "doomdef.h"
#include "android_glue.h"

#define SAMPLECOUNT   512      /* only used to pad sfx lengths, as in the original */
#define NUM_CHANNELS  8
#define SAMPLERATE    11025
#define OUT_RATE      44100
#define UPSAMPLE      (OUT_RATE/SAMPLERATE)   /* 4 */

/* doomdef.h defines SNDSERV: the engine config table still references these. */
#ifdef SNDSERV
FILE*  sndserver = 0;
char*  sndserver_filename = "./sndserver ";
#endif

static pthread_mutex_t snd_lock = PTHREAD_MUTEX_INITIALIZER;

int lengths[NUMSFX];

static unsigned int  channelstep[NUM_CHANNELS];
static unsigned int  channelstepremainder[NUM_CHANNELS];
static unsigned char* channels[NUM_CHANNELS];
static unsigned char* channelsend[NUM_CHANNELS];
static int           channelstart[NUM_CHANNELS];
static int           channelhandles[NUM_CHANNELS];
static int           channelids[NUM_CHANNELS];

static int  steptable[256];
static int  vol_lookup[128*256];
static int* channelleftvol_lookup[NUM_CHANNELS];
static int* channelrightvol_lookup[NUM_CHANNELS];

static int sound_ready = 0;

/* Loads one sfx lump, padded to the mix buffer size. */
static void* getsfx (char* sfxname, int* len)
{
    unsigned char* sfx;
    unsigned char* paddedsfx;
    int  i, size, paddedsize, sfxlump;
    char name[20];

    sprintf (name, "ds%s", sfxname);

    /* DOOM II sounds are requested even with DOOM shareware: use a
     * default sound as replacement. */
    if (W_CheckNumForName (name) == -1)
        sfxlump = W_GetNumForName ("dspistol");
    else
        sfxlump = W_GetNumForName (name);

    size = W_LumpLength (sfxlump);
    sfx = (unsigned char*) W_CacheLumpNum (sfxlump, PU_STATIC);

    paddedsize = ((size-8 + (SAMPLECOUNT-1)) / SAMPLECOUNT) * SAMPLECOUNT;
    paddedsfx = (unsigned char*) Z_Malloc (paddedsize+8, PU_STATIC, 0);

    memcpy (paddedsfx, sfx, size);
    for (i = size; i < paddedsize+8; i++)
        paddedsfx[i] = 128;

    Z_Free (sfx);

    *len = paddedsize;
    return (void *) (paddedsfx + 8);
}

/* Adds a sound to the active channels. Called with snd_lock held. */
static int addsfx (int sfxid, int volume, int step, int seperation)
{
    static unsigned short handlenums = 0;
    int i, rc = -1;
    int oldest = gametic;
    int oldestnum = 0;
    int slot;
    int rightvol, leftvol;

    /* Chainsaw troubles: play these effects only one at a time. */
    if ( sfxid == sfx_sawup || sfxid == sfx_sawidl || sfxid == sfx_sawful
         || sfxid == sfx_sawhit || sfxid == sfx_stnmov || sfxid == sfx_pistol )
    {
        for (i = 0; i < NUM_CHANNELS; i++)
        {
            if (channels[i] && channelids[i] == sfxid)
            {
                channels[i] = 0;
                break;
            }
        }
    }

    for (i = 0; (i < NUM_CHANNELS) && (channels[i]); i++)
    {
        if (channelstart[i] < oldest)
        {
            oldestnum = i;
            oldest = channelstart[i];
        }
    }

    if (i == NUM_CHANNELS)
        slot = oldestnum;
    else
        slot = i;

    channels[slot] = (unsigned char *) S_sfx[sfxid].data;
    channelsend[slot] = channels[slot] + lengths[sfxid];

    if (!handlenums)
        handlenums = 100;

    channelhandles[slot] = rc = handlenums++;

    channelstep[slot] = step;
    channelstepremainder[slot] = 0;
    channelstart[slot] = gametic;

    /* Separation (stereo), range 1..256 */
    seperation += 1;

    leftvol = volume - ((volume*seperation*seperation) >> 16);
    seperation = seperation - 257;
    rightvol = volume - ((volume*seperation*seperation) >> 16);

    if (rightvol < 0 || rightvol > 127)
        I_Error ("rightvol out of bounds");
    if (leftvol < 0 || leftvol > 127)
        I_Error ("leftvol out of bounds");

    channelleftvol_lookup[slot] = &vol_lookup[leftvol*256];
    channelrightvol_lookup[slot] = &vol_lookup[rightvol*256];

    channelids[slot] = sfxid;

    return rc;
}

void I_SetChannels ()
{
    int i, j;
    int* steptablemid = steptable + 128;

    for (i = -128; i < 128; i++)
        steptablemid[i] = (int)(pow (2.0, (i/64.0)) * 65536.0);

    /* Volume lookup; also turns unsigned samples into signed ones. */
    for (i = 0; i < 128; i++)
        for (j = 0; j < 256; j++)
            vol_lookup[i*256+j] = (i*(j-128)*256)/127;
}

void I_SetSfxVolume (int volume)
{
    snd_SfxVolume = volume;
}

void I_SetMusicVolume (int volume)
{
    snd_MusicVolume = volume;
}

int I_GetSfxLumpNum (sfxinfo_t* sfx)
{
    char namebuf[9];
    sprintf (namebuf, "ds%s", sfx->name);
    return W_GetNumForName (namebuf);
}

int I_StartSound (int id, int vol, int sep, int pitch, int priority)
{
    int handle;
    (void)priority;

    if (!sound_ready)
        return 0;

    pthread_mutex_lock (&snd_lock);
    handle = addsfx (id, vol, steptable[pitch], sep);
    pthread_mutex_unlock (&snd_lock);
    return handle;
}

void I_StopSound (int handle)
{
    (void)handle;
}

int I_SoundIsPlaying (int handle)
{
    return gametic < handle;
}

/* Mixes one 11025 Hz stereo sample from all active channels.
 * Called with snd_lock held. */
static void mix_one (int *outl, int *outr)
{
    int dl = 0, dr = 0, chan;
    unsigned int sample;

    for (chan = 0; chan < NUM_CHANNELS; chan++)
    {
        if (channels[chan])
        {
            sample = *channels[chan];
            dl += channelleftvol_lookup[chan][sample];
            dr += channelrightvol_lookup[chan][sample];
            channelstepremainder[chan] += channelstep[chan];
            channels[chan] += channelstepremainder[chan] >> 16;
            channelstepremainder[chan] &= 65536-1;

            if (channels[chan] >= channelsend[chan])
                channels[chan] = 0;
        }
    }

    if (dl > 0x7fff) dl = 0x7fff; else if (dl < -0x8000) dl = -0x8000;
    if (dr > 0x7fff) dr = 0x7fff; else if (dr < -0x8000) dr = -0x8000;
    *outl = dl;
    *outr = dr;
}

/* Audio thread callback: 44100 Hz stereo int16. */
static void audio_fill (short *out, int frames)
{
    static int prevl = 0, prevr = 0, curl = 0, curr = 0, phase = 0;
    int i;

    pthread_mutex_lock (&snd_lock);
    for (i = 0; i < frames; i++)
    {
        if (phase == 0)
        {
            prevl = curl;
            prevr = curr;
            mix_one (&curl, &curr);
        }
        out[2*i]   = (short)(prevl + (curl - prevl) * phase / UPSAMPLE);
        out[2*i+1] = (short)(prevr + (curr - prevr) * phase / UPSAMPLE);
        phase = (phase + 1) % UPSAMPLE;
    }
    pthread_mutex_unlock (&snd_lock);
}

/* Mixing happens in the audio callback, so these are no-ops. */
void I_UpdateSound (void) { }
void I_SubmitSound (void) { }

void I_UpdateSoundParams (int handle, int vol, int sep, int pitch)
{
    (void)handle; (void)vol; (void)sep; (void)pitch;
}

void I_ShutdownSound (void)
{
    sound_ready = 0;
    Glue_AudioStop ();
}

void I_InitSound ()
{
    int i;

    fprintf (stderr, "I_InitSound: ");

    for (i = 1; i < NUMSFX; i++)
    {
        if (!S_sfx[i].link)
        {
            S_sfx[i].data = getsfx (S_sfx[i].name, &lengths[i]);
        }
        else
        {
            S_sfx[i].data = S_sfx[i].link->data;
            /* (original had a pointer-diff / sizeof bug here) */
            lengths[i] = lengths[S_sfx[i].link - S_sfx];
        }
    }

    fprintf (stderr, " pre-cached all sound data\n");

    sound_ready = 1;
    Glue_AudioStart (audio_fill);

    fprintf (stderr, "I_InitSound: sound module ready\n");
}

/* ---- MUSIC: not implemented (no MIDI/MUS synth yet) ---- */
void I_InitMusic (void)        { }
void I_ShutdownMusic (void)    { }

static int looping = 0;
static int musicdies = -1;

void I_PlaySong (int handle, int looping_)
{
    (void)handle; (void)looping_;
    musicdies = gametic + TICRATE*30;
}
void I_PauseSong (int handle)  { (void)handle; }
void I_ResumeSong (int handle) { (void)handle; }
void I_StopSong (int handle)
{
    (void)handle;
    looping = 0;
    musicdies = 0;
}
void I_UnRegisterSong (int handle) { (void)handle; }
int  I_RegisterSong (void* data)   { (void)data; return 1; }
int  I_QrySongPlaying (int handle)
{
    (void)handle;
    return looping || musicdies > gametic;
}

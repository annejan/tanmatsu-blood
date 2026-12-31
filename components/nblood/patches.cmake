# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
#
# The changes to NBlood's files, made in copies (CMakeLists.txt).

# The map limits of the original game: 1024 sectors, 8192 walls and 4096
# sprites (the largest map, CP09, has 986, 8002 and 1200). NBlood's own
# limits cost 8 MB more. And the largest screen that the panel can show.
nb_patch(build/include/build.h
"# define MAXSECTORS MAXSECTORSV8
# define MAXWALLS MAXWALLSV8
# define MAXSPRITES MAXSPRITESV8

# define MAXXDIM 10240
# define MAXYDIM 4320
# define MINXDIM 640
# define MINYDIM 480"
"# define MAXSECTORS MAXSECTORSV7
# define MAXWALLS MAXWALLSV7
# define MAXSPRITES MAXSPRITESV7

# define MAXXDIM 1024
# define MAXYDIM 640
# define MINXDIM 320
# define MINYDIM 200"
"#define MAXTILES 30720"
"#define MAXTILES 10240"
"#define MAXVOXELS 2048"
"#define MAXVOXELS 256"
)
nb_patch(blood/src/db.h
"#define kMaxXSprites 16384
#define kMaxXWalls 16384
#define kMaxXSectors 4096"
"#define kMaxXSprites 2048
#define kMaxXWalls 1024
#define kMaxXSectors 512"
)
nb_patch(blood/src/levels.h
"  #define kMaxLevels 64"
"  #define kMaxLevels 16"
)
nb_patch(blood/src/view.cpp
"#define kMaxInterpolations (16384+kMaxInterpolationsPanning)"
"#define kMaxInterpolations (4096+kMaxInterpolationsPanning)"
"    char tempbuf[80]@SEMI@
    int width = tilesiz[nTile].x+1@SEMI@
    x <<= 16@SEMI@"
# Digits and a wide loading picture come from NBlood's own nblood.pk3, which
# this port does not bring. The game's digits have the same size.
"    char tempbuf[80]@SEMI@
    if (nTile >= kSBarNumberHealth && nTile < kSBarNegative && tilesiz[nTile].x == 0)
        nTile = nTile == kSBarNumberHealth ? 2190 : 2240@SEMI@
    int width = tilesiz[nTile].x+1@SEMI@
    x <<= 16@SEMI@"
"        if (yxaspect >= 65536)
        {"
"        if (yxaspect >= 65536 || tilesiz[kLoadScreenWideBack].x == 0)
        {"
)
# The loader does not look at the limits: a larger map would write past the
# arrays.
nb_patch(blood/src/db.cpp
"    numwalls = mapHeader.at21@SEMI@"
"    numwalls = mapHeader.at21@SEMI@
    if ((unsigned)mapHeader.at1f >= kMaxSectors || (unsigned)mapHeader.at21 > kMaxWalls || (unsigned)mapHeader.at23 > kMaxSprites)
        ThrowError(\"This map is too large: %d sectors, %d walls, %d sprites\", mapHeader.at1f, mapHeader.at21, mapHeader.at23)@SEMI@"
)
# Room over room is for maps of a later format only: one level of it.
nb_patch(build/src/engine_priv.h
"# define YAX_MAXDRAWS 8"
"# define YAX_MAXDRAWS 1"
)
nb_patch(build/src/cache1d.cpp
"#define MAXCACHEOBJECTS 16384"
"#define MAXCACHEOBJECTS 4096"
)

# The engine asks for at least 640x400 and divides that by a scale of its
# own. The panel's PPA scales here.
nb_patch(build/src/engine.cpp
# Half a megabyte for each width of the view that is in use, for voxels.
# Upstream uses this smaller size on phones.
"# define DISTRECIPSIZ 131072"
"# define DISTRECIPSIZ (65536+256)"
"    daupscaledxdim = max(640, daupscaledxdim)@SEMI@
    daupscaledydim = max(400, daupscaledydim)@SEMI@"
"    daupscaledxdim = max(320, daupscaledxdim)@SEMI@
    daupscaledydim = max(200, daupscaledydim)@SEMI@
    daupscalefactor = 1@SEMI@
    videoCheckMode(&daupscaledxdim, &daupscaledydim, dabpp, davidoption, 0)@SEMI@"
# The tilted view (delirium) is 320x320, also when the screen is lower.
"          { (void **)&mirrorBuffer, (size_t) (xdim * ydim)},"
"          { (void **)&mirrorBuffer, (size_t) max(xdim * ydim, 320 * 320)},"
"          { (void **)&lookups, (ydim << 2) * (sizeof(lookups[0]) << 1) },"
"          { (void **)&lookups, (clamped_ydim << 2) * (sizeof(lookups[0]) << 1) },"
"    horizlookup2 = lookups + (ydim << 2)@SEMI@"
"    horizlookup2 = lookups + (clamped_ydim << 2)@SEMI@"
# As for baselayer.cpp below.
"        *dynarray[i].ptr = Xrealloc(*dynarray[i].ptr, dynarray[i].size)@SEMI@"
"        *dynarray[i].ptr = bl_fast_realloc(*dynarray[i].ptr, dynarray[i].size)@SEMI@"
# A walk through all walls for each picture, for a flag of EDuke32 that the
# game's maps do not have. Look at 128 walls each time, and do the walk when
# one has the flag.
"    for (int i = 0@SEMI@ i < numwalls@SEMI@ ++i)
    {
        if ((wall[i].cstat & CSTAT_WALL_ROTATE_90) != CSTAT_WALL_ROTATE_90)"
"    static int blWalls, blNext@SEMI@
    static bool blRotated@SEMI@
    if (blWalls != numwalls)
    {
        blWalls = numwalls@SEMI@
        blNext = 0@SEMI@
        blRotated = false@SEMI@
    }
    for (int n = 128@SEMI@ n > 0 && blNext < numwalls@SEMI@ --n, ++blNext)
        blRotated |= (wall[blNext].cstat & CSTAT_WALL_ROTATE_90) != 0@SEMI@
    if (blNext >= numwalls)
        blNext = 0@SEMI@

    for (int i = 0@SEMI@ blRotated && i < numwalls@SEMI@ ++i)
    {
        if ((wall[i].cstat & CSTAT_WALL_ROTATE_90) != CSTAT_WALL_ROTATE_90)"
)

# The heap instead of smmalloc: port/bl_alloc.h.
nb_patch(build/include/compat.h
"#include \"smmalloc.h\""
"#include \"bl_alloc.h\""
)

# The clock: esp_timer instead of enet's.
nb_patch(build/src/timer.cpp
"#include \"enet.h\""
"extern \"C\" void bl_gettime(struct timespec*)@SEMI@"
"    enet_gettime(CLOCK_TYPE, &ts)@SEMI@"
"    bl_gettime(&ts)@SEMI@"
)

# Tile files: Cryptic Passage has its own for 7 and 15 (blood.cpp reads
# those into memory and keeps them there: see below), and the files stay
# open: opening one takes a search through the folder on the card.
nb_patch(build/src/tiles.cpp
"        Bsnprintf(artfilename, sizeof(artfilename), artfilenameformat, tilefilei)@SEMI@

        return artfilename@SEMI@"
"        Bsnprintf(artfilename, sizeof(artfilename), artfilenameformat, tilefilei)@SEMI@

        return bl_art_name(tilefilei, artfilename)@SEMI@"
"static int32_t tilefileoffs[MAXTILES]@SEMI@"
"static int32_t tilefileoffs[MAXTILES]@SEMI@
static int32_t blArtFiles[MAXARTFILES_BASE]@SEMI@  // the open files: handle + 1"
"        if (artfil != buildvfs_kfd_invalid)
            kclose(artfil)@SEMI@

        char const *fn = artGetIndexedFileName(tfn)@SEMI@

        artfil = kopen4loadfrommod(fn, 0)@SEMI@"
"        if (artfil != buildvfs_kfd_invalid && artfilnum >= MAXARTFILES_BASE)
            kclose(artfil)@SEMI@

        char const *fn = artGetIndexedFileName(tfn)@SEMI@

        artfil = tfn < MAXARTFILES_BASE && blArtFiles[tfn] ? blArtFiles[tfn] - 1 : kopen4loadfrommod(fn, 0)@SEMI@
        if (tfn < MAXARTFILES_BASE && artfil != buildvfs_kfd_invalid)
            blArtFiles[tfn] = artfil + 1@SEMI@"
"#include \"compat.h\""
"#include \"compat.h\"
extern \"C\" const char* bl_art_name(int number, const char* name)@SEMI@"
)

nb_patch(blood/src/blood.cpp
# CPART07.AR_ and CPART15.AR_: bl_art_name() above.
"    LoadExtraArts()@SEMI@"
""
# 27.7 MB of sounds, read at each start of a level. They load when they are
# heard.
"    gSoundRes.PrecacheSounds()@SEMI@"
""
# The tiles of a level, until the cache is three quarters full.
"    int percentDisplayed = -1@SEMI@

    for (int i=0@SEMI@ i<kMaxTiles"
"    int percentDisplayed = -1@SEMI@
    int blBytes = 0@SEMI@

    for (int i=0@SEMI@ i<kMaxTiles"
"            if (waloff[i] == 0)
                tileLoad((int16_t)i)@SEMI@"
"            if (waloff[i] == 0 && (blBytes += tilesiz[i].x * tilesiz[i].y) < MAXCACHE1DSIZE / 4 * 3)
                tileLoad((int16_t)i)@SEMI@"
)

# The tile cache. The settings file cannot change it.
nb_patch(blood/src/tile.cpp
"int32_t MAXCACHE1DSIZE = (96*1024*1024)@SEMI@"
"int32_t MAXCACHE1DSIZE = (8*1024*1024)@SEMI@"
)
nb_patch(blood/src/config.cpp
"    if (cachesize > MAXCACHE1DSIZE)
        MAXCACHE1DSIZE = cachesize@SEMI@"
""
"    MixRate = 48000@SEMI@"
"    MixRate = 22050@SEMI@"
"    NumVoices = 64@SEMI@"
"    NumVoices = 32@SEMI@"
)

# The resource cache gives its oldest entries back when memory runs low:
# port/bl_memory.cpp. new[] never says that there is none.
nb_patch(blood/src/resource.cpp
"void *Resource::Alloc(int nSize)
{"
"extern \"C\" void* bl_resource_alloc(int bytes, bool last_try)@SEMI@

void *Resource::Alloc(int nSize)
{"
"    void* p = new char[nSize]@SEMI@"
"    void* p = bl_resource_alloc(nSize, false)@SEMI@"
"        p = new char[nSize]@SEMI@
        if (p)
            return p@SEMI@
    }"
"        p = bl_resource_alloc(nSize, false)@SEMI@
        if (p)
            return p@SEMI@
    }
    p = bl_resource_alloc(nSize, true)@SEMI@
    if (p)
        return p@SEMI@"
)

# The arrow keys walk as well.
nb_patch(blood/src/_functio.h
"   \"W\", \"Kpad8\","
"   \"W\", \"Up\","
"   \"S\", \"Kpad2\","
"   \"S\", \"Down\","
)

# Division without tables: port/bl_div.h.
nb_patch(build/include/pragmas.h
"#define DIVTABLESIZE 16384"
"#include \"bl_div.h\"
#define DIVTABLESIZE 1"
"    if ((d != lastd_s64) & !((uint64_t)d < DIVTABLESIZE))
        divtable64[0] = libdivide_s64_gen((lastd_s64 = d))@SEMI@

    return libdivide_s64_do(n, &divtable64[((uint64_t)d < DIVTABLESIZE) * d])@SEMI@"
"    return bl_div64(n, d)@SEMI@"
"    if ((d != lastd_s32) & !((uint32_t)d < DIVTABLESIZE))
        divtable32[0] = libdivide_s32_gen((lastd_s32 = d))@SEMI@

    return libdivide_s32_do(n, &divtable32[((uint32_t)d < DIVTABLESIZE) * d])@SEMI@"
"    return bl_div32(n, d)@SEMI@"
"    if ((d != lastd_s64_b) & !((uint64_t)d < DIVTABLESIZE))
        bfdivtable64[0] = libdivide_s64_branchfree_gen((lastd_s64_b = d))@SEMI@

    return libdivide_s64_branchfree_do(n, &bfdivtable64[((uint64_t)d < DIVTABLESIZE) * d])@SEMI@"
"    return bl_div64(n, d)@SEMI@"
"    if ((d != lastd_s32_b) & !((uint32_t)d < DIVTABLESIZE))
        bfdivtable32[0] = libdivide_s32_branchfree_gen((lastd_s32_b = d))@SEMI@

    return libdivide_s32_branchfree_do(n, &bfdivtable32[((uint32_t)d < DIVTABLESIZE) * d])@SEMI@"
"    return bl_div32(n, d)@SEMI@"
)

# The tables of one number for each column and row go to internal RAM.
nb_patch(build/src/baselayer.cpp
"        ylookup = (intptr_t *)Xaligned_alloc(16, lastyidx * sizeof(intptr_t))@SEMI@"
"        ylookup = (intptr_t *)bl_fast_realloc(NULL, lastyidx * sizeof(intptr_t))@SEMI@"
)

# Three callers play the song's name that the level or a saved game holds.
# It may be a CD track that is not there, or that is switched off by now.
nb_patch(blood/src/osdcmd.cpp
"        sndPlaySong(gGameOptions.zLevelSong, true)@SEMI@"
"        levelTryPlayMusicOrNothing(gGameOptions.nEpisode, gGameOptions.nLevel)@SEMI@"
)
nb_patch(blood/src/menu.cpp
"        if (gGameStarted || gDemo.at1)
            sndPlaySong(gGameOptions.zLevelSong, true)@SEMI@"
"        if (gGameStarted || gDemo.at1)
            levelTryPlayMusicOrNothing(gGameOptions.nEpisode, gGameOptions.nLevel)@SEMI@"
"    if (MusicToggle && (gGameStarted || gDemo.at1))
        sndPlaySong(gGameOptions.zLevelSong, true)@SEMI@"
"    if (MusicToggle && (gGameStarted || gDemo.at1))
        levelTryPlayMusicOrNothing(gGameOptions.nEpisode, gGameOptions.nLevel)@SEMI@"
"    ASS_SF2,
}@SEMI@"
"}@SEMI@"
"    \".SF2 SYNTH\","
""
)

# A sound is locked in the cache twice when it starts and unlocked once when
# it ends: none would ever leave the cache.
nb_patch(blood/src/sfx.cpp
"        pData = (char*)gSoundRes.Lock(pBonkle->hSnd)@SEMI@
        if (gStereo)
        {
            pBonkle->lChan = FX_PlayRaw(pData + lPhase, size - lPhase, lPitch, 0, lVol, lVol, 0, priority, fix16_one, (intptr_t)&pBonkle->lChan)@SEMI@"
"        if (gStereo)
        {
            pBonkle->lChan = FX_PlayRaw(pData + lPhase, size - lPhase, lPitch, 0, lVol, lVol, 0, priority, fix16_one, (intptr_t)&pBonkle->lChan)@SEMI@"
"        pData = (char*)gSoundRes.Lock(pBonkle->hSnd)@SEMI@
        if (gStereo)
        {
            pBonkle->lChan = FX_PlayRaw(pData + lPhase, size - lPhase, lPitch, 0, lVol, lVol, 0, priority, fix16_one, (intptr_t)& pBonkle->lChan)@SEMI@"
"        if (gStereo)
        {
            pBonkle->lChan = FX_PlayRaw(pData + lPhase, size - lPhase, lPitch, 0, lVol, lVol, 0, priority, fix16_one, (intptr_t)& pBonkle->lChan)@SEMI@"
)

# No CD track: the MIDI song instead of silence.
nb_patch(blood/src/levels.cpp
"    bool bReturn = !!sndPlaySong(buffer, true)@SEMI@"
"    bool bReturn = !!sndPlaySong(buffer, true)@SEMI@
    if (bReturn && CDAudioToggle && gEpisodeInfo[nEpisode].levelsInfo[nLevel].SongId > 0)
    {
        strncpy(buffer, gEpisodeInfo[nEpisode].levelsInfo[nLevel].Song, BMAX_PATH)@SEMI@
        bReturn = !!sndPlaySong(buffer, true)@SEMI@
    }"
# Upstream reads this one only for the modern maps, but uses it always:
# without it the level's statistics do not show.
"    pLevelInfo->Weather = pIni->GetKeyInt(pzSection, \"Weather\", -0)@SEMI@"
"    pLevelInfo->Weather = pIni->GetKeyInt(pzSection, \"Weather\", -0)@SEMI@
    pLevelInfo->showEndScr = pIni->GetKeyBool(pzSection, \"ShowEndingScreen\", 1)@SEMI@"
)
nb_patch(blood/src/sound.cpp
# The CD tracks are streamed from the card by the port (port/bl_music.c).
"#include \"sound.h\""
"#include \"sound.h\"
#include \"bl_tanmatsu.h\""
"    int32_t fp = S_OpenAudio(songName, 0, 1)@SEMI@"
"    char const *const pzExt = Bstrrchr(songName, '.')@SEMI@
    if (pzExt && !Bstrcasecmp(pzExt, \".ogg\"))
    {
        if (!bl_music_play(songName, bLoop))
            return 2@SEMI@
        bl_music_volume(MusicVolume)@SEMI@
        if (bWaveMusic && nWaveMusicHandle >= 0)
            FX_StopSound(nWaveMusicHandle)@SEMI@
        nWaveMusicHandle = -1@SEMI@
        bWaveMusic = false@SEMI@
        MUSIC_StopSong()@SEMI@
        ALIGNED_FREE_AND_NULL(pSongPtr)@SEMI@
        nSongSize = 0@SEMI@
        return 0@SEMI@
    }
    int32_t fp = S_OpenAudio(songName, 0, 1)@SEMI@"
"        MUSIC_SetVolume(MusicVolume)@SEMI@
        int32_t retval"
"        MUSIC_SetVolume(MusicVolume)@SEMI@
        bl_music_stop()@SEMI@
        int32_t retval"
"    if (!Bmemcmp(pNewSongPtr, \"MThd\", 4))"
"    bl_music_stop()@SEMI@
    if (!Bmemcmp(pNewSongPtr, \"MThd\", 4))"
"    // MUSIC_SetVolume(0)@SEMI@
    MUSIC_StopSong()@SEMI@"
"    bl_music_stop()@SEMI@
    // MUSIC_SetVolume(0)@SEMI@
    MUSIC_StopSong()@SEMI@"
"    MUSIC_SetVolume(nVolume)@SEMI@"
"    bl_music_volume(nVolume)@SEMI@
    MUSIC_SetVolume(nVolume)@SEMI@"
"    MUSIC_StopSong()@SEMI@

    ALIGNED_FREE_AND_NULL(pSongPtr)@SEMI@
    nSongSize = 0@SEMI@"
"    bl_music_stop()@SEMI@
    MUSIC_StopSong()@SEMI@

    ALIGNED_FREE_AND_NULL(pSongPtr)@SEMI@
    nSongSize = 0@SEMI@"
# The driver is always stereo.
"    nStatus = FX_Init(NumVoices, NumChannels, MixRate, initdata)@SEMI@"
"    nStatus = FX_Init(NumVoices, 2, MixRate, initdata)@SEMI@"
# A sound that takes the channel of another one must unlock that one's data.
"    if (pChannel->hVoice > 0)
        sndKillSound(pChannel)@SEMI@
    pChannel->at5 = gSoundRes.Lookup(pzSound, \"RAW\")@SEMI@"
"    blFreeChannel(pChannel)@SEMI@
    pChannel->at5 = gSoundRes.Lookup(pzSound, \"RAW\")@SEMI@"
"    if (pChannel->hVoice > 0)
        sndKillSound(pChannel)@SEMI@
    pChannel->at5 = gSoundRes.Lookup(pEffect->rawName, \"RAW\")@SEMI@"
"    blFreeChannel(pChannel)@SEMI@
    pChannel->at5 = gSoundRes.Lookup(pEffect->rawName, \"RAW\")@SEMI@"
"    if (pChannel->hVoice > 0)
        sndKillSound(pChannel)@SEMI@
    pChannel->at5 = gSoundRes.Lookup(nSound, \"WAV\")@SEMI@"
"    blFreeChannel(pChannel)@SEMI@
    pChannel->at5 = gSoundRes.Lookup(nSound, \"WAV\")@SEMI@"
"    if (pChannel->hVoice > 0)
        sndKillSound(pChannel)@SEMI@
    nVolume *= 80@SEMI@"
"    blFreeChannel(pChannel)@SEMI@
    nVolume *= 80@SEMI@"
"        pChannel->at4 &= ~1@SEMI@
    }
}

void sndStartWavID("
"        pChannel->at4 &= ~1@SEMI@
    }
    gSoundRes.Unlock(hSfx)@SEMI@
}

void sndStartWavID("
"void sndStartSample(const char *pzSound,"
"static void blFreeChannel(SAMPLE2D *pChannel)
{
    if (pChannel->hVoice > 0)
        sndKillSound(pChannel)@SEMI@
    if (!pChannel->at5)
        return@SEMI@
    if (pChannel->at4 & 2)
    {
        gSoundRes.Free(pChannel->at5)@SEMI@
        pChannel->at4 &= ~2@SEMI@
    }
    else
        gSoundRes.Unlock(pChannel->at5)@SEMI@
    pChannel->at5 = 0@SEMI@
}

void sndStartSample(const char *pzSound,"
)

# Who looks at the presses: port/bl_layer.cpp hands them out one by one.
nb_patch(blood/src/gamemenu.cpp
"void CGameMenuMgr::Process(void)
{
    if (!pActiveMenu)
        return@SEMI@"
"extern \"C\" uint32_t bl_menu_looks@SEMI@

void CGameMenuMgr::Process(void)
{
    if (!pActiveMenu)
        return@SEMI@

    bl_menu_looks++@SEMI@"
)
nb_patch(mact/src/joystick.cpp
"int32_t JOYSTICK_GetControllerButtons(void)
{"
"extern \"C\" uint32_t bl_pad_looks@SEMI@

int32_t JOYSTICK_GetControllerButtons(void)
{
    bl_pad_looks++@SEMI@"
"void JOYSTICK_ClearAllButtons(void)
{"
"void JOYSTICK_ClearAllButtons(void)
{
    bl_pad_looks++@SEMI@"
)
# A film or a page that waits for a press takes only presses made at it.
nb_patch(blood/src/credits.cpp
"inline char keyJoyGetScan(void)
{"
"extern \"C\" void bl_forget_presses(void)@SEMI@

inline char keyJoyGetScan(void)
{"
"    totalclock = 0@SEMI@
    ctrlClearAllInput()@SEMI@"
"    totalclock = 0@SEMI@
    bl_forget_presses()@SEMI@
    ctrlClearAllInput()@SEMI@"
"    ClockTicks nStartTime = totalclock@SEMI@
"
"    ClockTicks nStartTime = totalclock@SEMI@

    bl_forget_presses()@SEMI@
"
)

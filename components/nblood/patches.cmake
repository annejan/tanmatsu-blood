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
)
nb_patch(blood/src/db.h
"#define kMaxXSprites 16384
#define kMaxXWalls 16384
#define kMaxXSectors 4096"
"#define kMaxXSprites 4096
#define kMaxXWalls 2048
#define kMaxXSectors 1024"
)

# The engine asks for at least 640x400 and divides that by a scale of its
# own. The panel's PPA scales here.
nb_patch(build/src/engine.cpp
"    daupscaledxdim = max(640, daupscaledxdim)@SEMI@
    daupscaledydim = max(400, daupscaledydim)@SEMI@"
"    daupscaledxdim = max(320, daupscaledxdim)@SEMI@
    daupscaledydim = max(200, daupscaledydim)@SEMI@"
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
"    MixRate = 44100@SEMI@"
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

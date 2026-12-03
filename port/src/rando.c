/* DK64-Randomizer seeds: the seed block (port/include/port/rando.h) and what the game asks of it.
 * The page compiles a .lanky into the block (web/src/game/rando/) and hands it over before callMain:
 * port_rando_buffer(size) returns where to write it, port_rando_commit(size, fingerprint) checks and parses it.
 * The headless runner reads a compiled block with --rando <file> (tools/rando.mjs compiles one).
 * The block lives in this file's .bss, part of every quicksave snapshot; the keep range below holds this session's
 * block across a quickload as well (quicksaves are tied to the seed by the page's build id anyway). */
#include "port_internal.h"
#include <emscripten.h>
#include <string.h>

static u8 sBlob[RANDO_MAX_SIZE] __attribute__((aligned(8)));

/* parsed view of sBlob (pointers into it; rebuilt on commit, kept as they are by a quickload) */
typedef struct {
    u32 size;
    u32 fingerprint[4]; /* first 16 bytes of the block's SHA-256, big-endian words */
    const RandoGame *game;
    const RandoItem *start;
    u32 startCount;
    const RandoLocation *locs;
    u32 locCount;
    u16 byFlag[RANDO_MAX_LOCATIONS];   /* location indices sorted by flag */
    u16 byObject[RANDO_MAX_LOCATIONS]; /* RANDO_LOC_OBJECT indices sorted by (map, objectId) */
    u32 objectCount;
} RandoState;

static RandoState sRando;

const RandoGame *gRandoGame; /* NULL: no seed (vanilla) */

static void fixObjectFlags(void);

void portRandoQsRanges(QsSink *out) {
    QS_KEEP(out, sBlob);
    QS_KEEP(out, sRando);
    QS_KEEP(out, gRandoGame);
}

static int flagOrder(const void *a, const void *b) {
    const RandoLocation *x = &sRando.locs[*(const u16 *)a], *y = &sRando.locs[*(const u16 *)b];
    return x->flag - y->flag;
}

static u32 objectKey(const RandoLocation *l) {
    return ((u32)l->map << 16) | l->objectId;
}

static int objectOrder(const void *a, const void *b) {
    u32 x = objectKey(&sRando.locs[*(const u16 *)a]), y = objectKey(&sRando.locs[*(const u16 *)b]);
    return x < y ? -1 : x > y;
}

/* 0 with a log line when the block is malformed */
static int parse(u32 size) {
    const RandoHeader *h = (const RandoHeader *)sBlob;
    u32 off = sizeof(RandoHeader), i;
    memset(&sRando, 0, sizeof sRando);
    gRandoGame = NULL;
    if (size < sizeof(RandoHeader) || h->magic != RANDO_MAGIC || h->size != size) {
        portLog("PORT: rando: not a seed block");
        return 0;
    }
    if (h->format != RANDO_FORMAT) {
        portLog("PORT: rando: seed block format %u, this build reads %u", h->format, RANDO_FORMAT);
        return 0;
    }
    for (i = 0; i < h->chunkCount; i++) {
        const RandoChunk *c = (const RandoChunk *)(sBlob + off);
        const u8 *data = sBlob + off + sizeof(RandoChunk);
        if (off + sizeof(RandoChunk) > size || off + sizeof(RandoChunk) + c->size > size) {
            portLog("PORT: rando: chunk %u overruns the block", i);
            return 0;
        }
        switch (c->tag) {
        case RANDO_CHUNK_GAME:
            if (c->size < sizeof(RandoGame)) {
                return 0;
            }
            sRando.game = (const RandoGame *)data;
            break;
        case RANDO_CHUNK_START:
            if (c->size != c->count * sizeof(RandoItem)) {
                return 0;
            }
            sRando.start = (const RandoItem *)data;
            sRando.startCount = c->count;
            break;
        case RANDO_CHUNK_LOCATIONS:
            if (c->size != c->count * sizeof(RandoLocation) || c->count > RANDO_MAX_LOCATIONS) {
                portLog("PORT: rando: bad location table");
                return 0;
            }
            sRando.locs = (const RandoLocation *)data;
            sRando.locCount = c->count;
            break;
        default:
            break; /* unknown chunks: a newer compiler's extras the format version would have flagged */
        }
        off += sizeof(RandoChunk) + ((c->size + 3) & ~3u);
    }
    if (sRando.game == NULL) {
        portLog("PORT: rando: no game chunk");
        return 0;
    }
    fixObjectFlags();
    for (i = 0; i < sRando.locCount; i++) {
        sRando.byFlag[i] = i;
        if (sRando.locs[i].kind == RANDO_LOC_OBJECT) {
            sRando.byObject[sRando.objectCount++] = i;
        }
    }
    qsort(sRando.byFlag, sRando.locCount, sizeof(u16), flagOrder);
    qsort(sRando.byObject, sRando.objectCount, sizeof(u16), objectOrder);
    sRando.size = size;
    return 1;
}

static void activate(void) {
    gRandoGame = sRando.game;
    portLog("PORT: rando: seed %d%d%d%d%d, %u locations, features 0x%x", ((const RandoHeader *)sBlob)->hash[0],
            ((const RandoHeader *)sBlob)->hash[1], ((const RandoHeader *)sBlob)->hash[2],
            ((const RandoHeader *)sBlob)->hash[3], ((const RandoHeader *)sBlob)->hash[4], sRando.locCount,
            gRandoGame->features);
}

/* web/src/game/rando/play.ts: where to write a block of `size` bytes; NULL if too large */
EMSCRIPTEN_KEEPALIVE u8 *port_rando_buffer(u32 size) {
    return size <= sizeof sBlob ? sBlob : NULL;
}

/* checks and adopts the block written to port_rando_buffer; fp0..fp3: the first 16 bytes of its SHA-256 (the save
 * binding). Before callMain only. 1 on success. */
EMSCRIPTEN_KEEPALIVE s32 port_rando_commit(u32 size, u32 fp0, u32 fp1, u32 fp2, u32 fp3) {
    if (size > sizeof sBlob || !parse(size)) {
        return 0;
    }
    sRando.fingerprint[0] = fp0;
    sRando.fingerprint[1] = fp1;
    sRando.fingerprint[2] = fp2;
    sRando.fingerprint[3] = fp3;
    activate();
    return 1;
}

#ifdef PORT_HEADLESS
EM_JS(int, port_node_read_rando, (u8 *dst, u32 cap, u32 *fp), {
    var fs = require('fs');
    var crypto = require('crypto');
    var data;
    try {
        data = new Uint8Array(fs.readFileSync(UTF8ToString(Module.portRandoPath)));
    } catch (e) {
        console.log('PORT: cannot read seed block: ' + e.message);
        return -1;
    }
    if (data.length > cap) {
        return -1;
    }
    HEAPU8.set(data, dst);
    var sha = crypto.createHash('sha256').update(data).digest();
    for (var i = 0; i < 4; i++) {
        HEAPU32[(fp >> 2) + i] = sha.readUInt32BE(i * 4);
    }
    return data.length;
});

/* --rando <file>: a compiled seed block */
int portRandoLoadFile(const char *path) {
    u32 fp[4];
    int n;
    EM_ASM({ Module.portRandoPath = $0; }, path);
    n = port_node_read_rando(sBlob, sizeof sBlob, fp);
    if (n < 0 || !parse((u32)n)) {
        return 0;
    }
    memcpy(sRando.fingerprint, fp, sizeof fp);
    activate();
    return 1;
}

static s32 sPokeFlag = -1;
static s32 sPokeSpawn;
static s32 sPokeCoins;
static s32 sPokeWarpMap = -1;
static s32 sPokeWarpExit;

/* --rando-poke: a seed location's reward for the game thread to give (src/global/450_main_loop.c) */
void portRandoPoke(s32 flag, s32 spawn) {
    sPokeFlag = flag;
    sPokeSpawn = spawn;
}

/* --rando-coins: coins for every kong (shop tests) */
void portRandoPokeCoins(s32 n) {
    sPokeCoins = n;
}

/* --rando-warp: a map transition (shop tests) */
void portRandoPokeWarp(s32 map, s32 exit) {
    sPokeWarpMap = map;
    sPokeWarpExit = exit;
}
#endif

s32 portRandoTakePokeWarp(s32 *exit) {
#ifdef PORT_HEADLESS
    s32 map = sPokeWarpMap;
    sPokeWarpMap = -1;
    *exit = sPokeWarpExit;
    return map;
#else
    *exit = 0;
    return -1;
#endif
}

s32 portRandoTakePokeCoins(void) {
#ifdef PORT_HEADLESS
    s32 n = sPokeCoins;
    sPokeCoins = 0;
    return n;
#else
    return 0;
#endif
}

s32 portRandoTakePoke(s32 *spawn) {
#ifdef PORT_HEADLESS
    s32 flag = sPokeFlag;
    sPokeFlag = -1;
    *spawn = sPokeSpawn;
    return flag;
#else
    *spawn = 0;
    return -1;
#endif
}

/* ---- queries (game code) ---- */

const RandoLocation *portRandoLocationByFlag(s32 flag) {
    s32 lo = 0, hi = (s32)sRando.locCount - 1;
    if (gRandoGame == NULL) {
        return NULL;
    }
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        const RandoLocation *l = &sRando.locs[sRando.byFlag[mid]];
        if (l->flag == flag) {
            return l;
        }
        if (l->flag < flag) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return NULL;
}

const RandoLocation *portRandoLocationByObject(s32 map, s32 objectId) {
    s32 lo = 0, hi = (s32)sRando.objectCount - 1;
    u32 key = ((u32)map << 16) | (u16)objectId;
    if (gRandoGame == NULL) {
        return NULL;
    }
    while (lo <= hi) {
        s32 mid = (lo + hi) / 2;
        const RandoLocation *l = &sRando.locs[sRando.byObject[mid]];
        u32 k = objectKey(l);
        if (k == key) {
            return l;
        }
        if (k < key) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return NULL;
}

const RandoLocation *portRandoLocations(u32 *count) {
    *count = gRandoGame ? sRando.locCount : 0;
    return sRando.locs;
}

const RandoItem *portRandoStartItems(u32 *count) {
    *count = gRandoGame ? sRando.startCount : 0;
    return sRando.start;
}

const u32 *portRandoFingerprint(void) {
    return sRando.fingerprint;
}

const u8 *portRandoHash(void) {
    return ((const RandoHeader *)sBlob)->hash;
}

/* ---- the save's seed binding and the counters the EEPROM has no room for ----
 * A seed's save keeps them in the last RANDO_TAIL_SIZE bytes of the EEPROM image, past the game's own data (which ends
 * at the "7.2" signature, ~1780 bytes in; eepromSaveRecords zeroes the rest, except this tail while a seed runs):
 *   +0   "WKRS", u8 version 1, 3 bytes 0, then the first 16 bytes of the seed block's SHA-256
 *   +24  per file slot 0..2, RANDO_TAIL_SLOT bytes:
 *          +0  bit per shop slot bought (placement index 0..127)
 *          +16 bits 3.. of each golden banana count (KongInventory.goldenBananas, 3 bits in EEPROM field 3): a nibble
 *              per (kong, world), kong * 8 + world, low nibble first
 * The bytes sit in sEepromSlotBuffer like the flags do, so they are saved, reverted and quicksaved with them. */
#define RANDO_TAIL_SLOTS 3
#define RANDO_TAIL_SLOT 40
#define RANDO_TAIL_HEADER 24
#define RANDO_TAIL_SIZE (RANDO_TAIL_HEADER + RANDO_TAIL_SLOTS * RANDO_TAIL_SLOT)
#define RANDO_TAIL_START (0x800 - RANDO_TAIL_SIZE)

static const u8 kTailMagic[4] = { 'W', 'K', 'R', 'S' };

u32 portRandoEepromTailStart(void) {
    return gRandoGame ? RANDO_TAIL_START : 0x800;
}

static void tailHeader(u8 out[RANDO_TAIL_HEADER]) {
    s32 i;
    memset(out, 0, RANDO_TAIL_HEADER);
    memcpy(out, kTailMagic, 4);
    out[4] = 1;
    for (i = 0; i < 16; i++) {
        out[8 + i] = (u8)(sRando.fingerprint[i / 4] >> (24 - 8 * (i % 4)));
    }
}

/* after the EEPROM is read and validated: marks the image as this seed's (web/src/game/rando/play.ts checks the mark
 * before the game starts, so a different one here is a bug; refusing keeps it from being overwritten). usedEnd: the
 * first byte past the game's own data. 1 when it marked the image (the caller saves it at once). */
static u8 *sEeprom; /* the EEPROM image the seed area is in (sEepromSlotBuffer) */

s32 portRandoEepromBind(u8 *eeprom, u32 usedEnd) {
    u8 want[RANDO_TAIL_HEADER];
    if (gRandoGame == NULL) {
        return 0;
    }
    sEeprom = eeprom;
    if (usedEnd > RANDO_TAIL_START) {
        portAbort("PORT: rando: the EEPROM data (%u bytes) overlaps the seed's save area at %u", usedEnd,
                  RANDO_TAIL_START);
    }
    tailHeader(want);
    if (memcmp(eeprom + RANDO_TAIL_START, kTailMagic, 4) == 0) {
        if (memcmp(eeprom + RANDO_TAIL_START, want, RANDO_TAIL_HEADER) != 0) {
            portAbort("PORT: rando: this save belongs to another seed");
        }
        return 0;
    }
    memset(eeprom + RANDO_TAIL_START, 0, RANDO_TAIL_SIZE);
    memcpy(eeprom + RANDO_TAIL_START, want, RANDO_TAIL_HEADER);
    return 1;
}

static u8 *tailSlot(u8 *eeprom, s32 slot) {
    return (gRandoGame != NULL && slot >= 0 && slot < RANDO_TAIL_SLOTS)
               ? eeprom + RANDO_TAIL_START + RANDO_TAIL_HEADER + slot * RANDO_TAIL_SLOT
               : NULL;
}

/* eepromClearSlotData: a new or erased file starts with nothing bought */
void portRandoEepromClearSlot(u8 *eeprom, s32 slot) {
    u8 *s = tailSlot(eeprom, slot);
    if (s != NULL) {
        memset(s, 0, RANDO_TAIL_SLOT);
    }
}

/* golden banana count bits 3..6 of (kong, world 0..7) */
u32 portRandoGbHigh(u8 *eeprom, s32 slot, s32 kong, s32 world) {
    u8 *s = tailSlot(eeprom, slot);
    s32 n = kong * 8 + world;
    if (s == NULL || kong < 0 || kong > 4 || world < 0 || world > 7) {
        return 0;
    }
    return (s[16 + n / 2] >> ((n & 1) * 4)) & 0xF;
}

void portRandoSetGbHigh(u8 *eeprom, s32 slot, s32 kong, s32 world, u32 high) {
    u8 *s = tailSlot(eeprom, slot);
    s32 n = kong * 8 + world;
    if (s == NULL || kong < 0 || kong > 4 || world < 0 || world > 7) {
        return;
    }
    s[16 + n / 2] = (u8)((s[16 + n / 2] & ~(0xF << ((n & 1) * 4))) | ((high & 0xF) << ((n & 1) * 4)));
}

/* ---- the file's shuffled items, derived from the checked locations ---- */

u8 flagGet(s16 flag, u8 bank); /* src/global/135D30_flags.c; bank 0: the current file's permanent flags */

static RandoInventory sInv;
static s32 sInvValid;

/* a location flag changed, or another file's flags were loaded */
void portRandoInventoryDirty(void) {
    sInvValid = 0;
}

/* src/global/135D30_flags.c flagSet, bank 0, after the write: a location is checked when its flag goes 0 -> 1, and
 * that is when its item is given (exactly once, however the game set the flag: a pickup, a medal, a cutscene) */
void portRandoFlagSet(s32 flag, s32 was, s32 now) {
    const RandoLocation *l;
    if (was == now) {
        return;
    }
    sInvValid = 0; /* also the vanilla flags of the types the seed doesn't shuffle */
    if (now && (l = portRandoLocationByFlag(flag)) != NULL) {
        PORT_TRACE(PORT_TRACE_MAP, "rando: location %d (flag 0x%x) gives item %d/%d/%d", l->location, flag, l->item.type,
                   l->item.level, l->item.kong);
        gridRandoGive(0, &l->item);
    }
}

/* ---- what the game shows for an item ---- */

static const s16 kBlueprintModels[5] = { 0xDE, 0xE0, 0xE1, 0xDD, 0xDF };
static const s16 kBlueprintActors[5] = { 0x4E, 0x4B, 0x4D, 0x4F, 0x4C };

/* the model-2 (setup object) type that shows `it`, -1 when none does. Moves and kongs have no model of their own in the
 * game: they show as a golden banana (the page names what was received). */
s32 portRandoItemModel(const RandoItem *it) {
    switch (it->type) {
    case RANDO_ITEM_GB:
    case RANDO_ITEM_MOVE:
    case RANDO_ITEM_KONG:
        return 0x74;
    case RANDO_ITEM_BLUEPRINT:
        return kBlueprintModels[it->kong < 5 ? it->kong : 0];
    case RANDO_ITEM_KEY:
        return 0x13C;
    case RANDO_ITEM_CROWN:
        return 0x18D;
    case RANDO_ITEM_MEDAL:
        return 0x90;
    case RANDO_ITEM_RAINBOW:
        return 0xB7;
    case RANDO_ITEM_COMPANYCOIN:
        return it->kong ? 0x28F : 0x48;
    case RANDO_ITEM_JUNK:
        return 0x57;
    default:
        return -1;
    }
}

/* the pickup actor that shows `it` where the game spawns a reward actor; 0 when there is none (medals and company
 * coins have no actor: those rewards are given where the actor would appear) */
s32 portRandoItemActor(const RandoItem *it) {
    switch (it->type) {
    case RANDO_ITEM_GB:
    case RANDO_ITEM_MOVE:
    case RANDO_ITEM_KONG:
        return 0x2D;
    case RANDO_ITEM_BLUEPRINT:
        return kBlueprintActors[it->kong < 5 ? it->kong : 0];
    case RANDO_ITEM_KEY:
        return 0x48;
    case RANDO_ITEM_CROWN:
        return 0x56;
    case RANDO_ITEM_RAINBOW:
        return 0x8C;
    case RANDO_ITEM_JUNK:
        return 0x2F;
    default:
        return 0;
    }
}

/* a model's size at setup scale 1 relative to the others (base-hack lib_items.c item_scales) */
static f32 modelScale(s32 type) {
    switch (type) {
    case 0x13C:
        return 0.17f;
    case 0x90:
        return 0.22f;
    case 0xDD:
    case 0xDE:
    case 0xDF:
    case 0xE0:
    case 0xE1:
        return 2.0f;
    case 0x48:
    case 0x28F:
        return 0.4f;
    default:
        return 0.25f;
    }
}

/* src/global/36880_model_slot.c modelSlotsLoadMap: a setup object that is a seed location shows the location's item.
 * Company coin objects keep their model (their own scripts give them; the flag hook then gives the item). */
void portRandoObjectModel(s32 map, s32 objectId, s16 *modelType, f32 *scale) {
    const RandoLocation *l = portRandoLocationByObject(map, objectId);
    s32 type;
    if (l == NULL || *modelType == 0x48 || *modelType == 0x28F || (type = portRandoItemModel(&l->item)) < 0) {
        return;
    }
    *scale = *scale * modelScale(type) / modelScale(*modelType);
    *modelType = (s16)type;
}

s32 portRandoShuffled(u32 bit) {
    return gRandoGame != NULL && (gRandoGame->shuffled & bit) != 0;
}

/* the item type at the location of `flag`, -1 when it is no location */
s32 portRandoLocationItemType(s32 flag) {
    const RandoLocation *l = portRandoLocationByFlag(flag);
    return l != NULL ? l->item.type : -1;
}

/* LOC_OBJECT records name the object's flag as the randomizer has it; the game's own table (gMapObjectFlags) is the one
 * its pickups set, and the two disagree for two Helm medals: the game's wins. Before the indices are built. */
static void fixObjectFlags(void) {
    u32 i;
    for (i = 0; i < sRando.locCount; i++) {
        RandoLocation *l = (RandoLocation *)&sRando.locs[i];
        s32 f;
        if (l->kind == RANDO_LOC_OBJECT && (f = flagMapObjectLookup(l->map, l->objectId)) >= 0) {
            l->flag = (s16)f;
        }
    }
}

static void addItem(RandoInventory *inv, const RandoItem *it) {
    u32 k = it->kong < 5 ? it->kong : 0;
    switch (it->type) {
    case RANDO_ITEM_KONG:
        inv->kongs |= 1 << k;
        break;
    case RANDO_ITEM_GB:
        inv->goldenBananas++;
        break;
    case RANDO_ITEM_BLUEPRINT:
        inv->blueprints[k]++;
        break;
    case RANDO_ITEM_FAIRY:
        inv->fairies++;
        break;
    case RANDO_ITEM_KEY:
        inv->keys |= 1 << (it->level & 7);
        break;
    case RANDO_ITEM_CROWN:
        inv->crowns++;
        break;
    case RANDO_ITEM_COMPANYCOIN:
        inv->companyCoins |= it->kong ? 2 : 1;
        break;
    case RANDO_ITEM_MEDAL:
        inv->medals++;
        break;
    case RANDO_ITEM_BEAN:
        inv->bean = 1;
        break;
    case RANDO_ITEM_PEARL:
        inv->pearls++;
        break;
    case RANDO_ITEM_RAINBOW:
        inv->rainbowCoins++;
        break;
    case RANDO_ITEM_JUNK:
        inv->junk++;
        break;
    case RANDO_ITEM_MOVE:
        switch (it->level) {
        case RANDO_MOVE_SPECIAL:
        case RANDO_MOVE_SPECIAL + 1:
        case RANDO_MOVE_SPECIAL + 2:
            inv->special[k] |= 1 << (it->level - RANDO_MOVE_SPECIAL);
            break;
        case RANDO_MOVE_SLAM:
            inv->slam++;
            break;
        case RANDO_MOVE_GUN:
            inv->guns |= 1 << k;
            break;
        case RANDO_MOVE_HOMING:
            inv->homing = 1;
            break;
        case RANDO_MOVE_SNIPER:
            inv->sniper = 1;
            break;
        case RANDO_MOVE_BELT:
            inv->belt++;
            break;
        case RANDO_MOVE_INSTRUMENT:
            inv->instruments |= 1 << k;
            break;
        case RANDO_MOVE_UPGRADE:
            inv->upgrades++;
            break;
        case RANDO_MOVE_FLAG:
            inv->flagMoves |= 1 << (it->kong & 7);
            break;
        case RANDO_MOVE_CLIMBING:
            inv->climbing = 1;
            break;
        case RANDO_MOVE_CAMERA_SHOCKWAVE:
            inv->flagMoves |= (1 << RANDO_FLAGMOVE_CAMERA) | (1 << RANDO_FLAGMOVE_SHOCKWAVE);
            break;
        case RANDO_MOVE_CANNONS:
            inv->cannons = 1;
            break;
        }
        break;
    }
}

extern s16 gWorldClearedFlags[8]; /* src/global/3C10_map_transition.c: the key flags */

static s32 countFlags(s32 first, s32 n) {
    s32 c = 0;
    for (; n > 0; n--, first++) {
        c += flagGet(first, 0);
    }
    return c;
}

/* a type the seed doesn't shuffle: its locations hold their own item, so the vanilla flags say what the file has */
static void vanillaHoldings(RandoInventory *inv) {
    u32 shuf = gRandoGame->shuffled;
    s32 k, w;
    if (!(shuf & RANDO_SHUF_BLUEPRINT)) {
        for (k = 0; k < 5; k++) {
            for (w = 0; w < 8; w++) {
                inv->blueprints[k] += flagGet(0x1D5 + w * 5 + k, 0);
            }
        }
    }
    if (!(shuf & RANDO_SHUF_KEY)) {
        for (k = 0; k < 8; k++) {
            if (flagGet(gWorldClearedFlags[k], 0)) {
                inv->keys |= 1 << k;
            }
        }
    }
    if (!(shuf & RANDO_SHUF_CROWN)) {
        inv->crowns += countFlags(0x261, 10);
    }
    if (!(shuf & RANDO_SHUF_MEDAL)) {
        inv->medals += countFlags(0x225, 40);
    }
    if (!(shuf & RANDO_SHUF_RAINBOW)) {
        inv->rainbowCoins += countFlags(0x2A6, 16);
    }
    if (!(shuf & RANDO_SHUF_NINTENDO) && flagGet(0x84, 0)) {
        inv->companyCoins |= 1;
    }
    if (!(shuf & RANDO_SHUF_RAREWARE) && flagGet(0x17B, 0)) {
        inv->companyCoins |= 2;
    }
}
/* ---- shop slots (RANDO_LOC_SHOP): bought when the slot's bit in the current file's seed area is set ---- */

extern u8 gEepromCurrentSlot; /* src/global/104F0_eeprom.c */

static s32 shopBought(u32 placement) {
    const u8 *s = sEeprom != NULL ? tailSlot(sEeprom, gEepromCurrentSlot) : NULL;
    return s != NULL && placement < 128 && (s[placement / 8] >> (placement % 8)) & 1;
}

/* the seed's shop slot at `placement` that holds something and is not bought yet; NULL when none */
const RandoLocation *portRandoShopOffer(s32 placement) {
    u32 i;
    if (gRandoGame == NULL) {
        return NULL;
    }
    for (i = 0; i < sRando.locCount; i++) {
        const RandoLocation *l = &sRando.locs[i];
        if (l->kind == RANDO_LOC_SHOP && l->objectId == placement) {
            return (l->item.type != RANDO_ITEM_NONE && !shopBought(placement)) ? l : NULL;
        }
    }
    return NULL;
}

/* what the slot costs now: a progressive move the tier price of the level the file holds */
s32 portRandoShopPrice(const RandoLocation *l) {
    const RandoInventory *inv = portRandoInventory();
    if (l->item.type == RANDO_ITEM_MOVE) {
        switch (l->item.level) {
        case RANDO_MOVE_SLAM:
            return gRandoGame->slamPrices[inv->slam > 2 ? 2 : inv->slam];
        case RANDO_MOVE_BELT:
            return gRandoGame->beltPrices[inv->belt > 1 ? 1 : inv->belt];
        case RANDO_MOVE_UPGRADE:
            return gRandoGame->upgradePrices[inv->upgrades > 2 ? 2 : inv->upgrades];
        }
    }
    return l->price;
}

/* marks the slot bought (every kong's, when they share it) and gives its item */
void portRandoShopBuy(const RandoLocation *l) {
    u8 *s = sEeprom != NULL ? tailSlot(sEeprom, gEepromCurrentSlot) : NULL;
    u32 i;
    if (s == NULL) {
        return;
    }
    for (i = 0; i < sRando.locCount; i++) {
        const RandoLocation *o = &sRando.locs[i];
        if (o->kind == RANDO_LOC_SHOP && o->location == l->location && o->objectId < 128) {
            s[o->objectId / 8] |= 1 << (o->objectId % 8);
        }
    }
    sInvValid = 0;
    PORT_TRACE(PORT_TRACE_MAP, "rando: shop slot %d (location %d) gives item %d/%d/%d", l->objectId, l->location,
               l->item.type, l->item.level, l->item.kong);
    gridRandoGive(0, &l->item);
}

/* 1 when the location's item has been received */
s32 portRandoLocationChecked(const RandoLocation *l) {
    if (l->kind == RANDO_LOC_SHOP) {
        return shopBought(l->objectId);
    }
    return flagGet(l->flag, 0) != 0;
}

/* calls `fn` once per checked location (a location with records in several maps, or a shop slot every kong shares,
 * counts once) */
#define RANDO_MAX_LOCATION_ID 4096
static void forEachChecked(void (*fn)(const RandoLocation *, void *), void *arg) {
    static u8 seen[RANDO_MAX_LOCATION_ID / 8];
    u32 i;
    memset(seen, 0, sizeof seen);
    for (i = 0; i < sRando.locCount; i++) {
        const RandoLocation *l = &sRando.locs[i];
        u32 id = l->location % RANDO_MAX_LOCATION_ID;
        if (!((seen[id / 8] >> (id % 8)) & 1) && portRandoLocationChecked(l)) {
            seen[id / 8] |= 1 << (id % 8);
            fn(l, arg);
        }
    }
}

static void addChecked(const RandoLocation *l, void *inv) {
    addItem(inv, &l->item);
}

const RandoInventory *portRandoInventory(void) {
    u32 i;
    if (sInvValid) {
        return &sInv;
    }
    memset(&sInv, 0, sizeof sInv);
    if (gRandoGame != NULL) {
        for (i = 0; i < sRando.startCount; i++) {
            addItem(&sInv, &sRando.start[i]);
        }
        sInv.kongs |= gRandoGame->startingKongs;
        sInv.keys |= gRandoGame->keysAtStart;
        vanillaHoldings(&sInv);
        forEachChecked(addChecked, &sInv);
    }
    sInvValid = 1;
    return &sInv;
}

/* ---- an item's name (the shops' widget, the page's "received" notice) ---- */

static const char *const kKongNames[5] = { "Donkey Kong", "Diddy Kong", "Lanky Kong", "Tiny Kong", "Chunky Kong" };
static const char *const kSpecialNames[5][3] = {
    { "Baboon Blast", "Strong Kong", "Gorilla Grab" },
    { "Chimpy Charge", "Rocketbarrel Boost", "Simian Spring" },
    { "Orangstand", "Baboon Balloon", "Orangstand Sprint" },
    { "Mini Monkey", "Pony Tail Twirl", "Monkeyport" },
    { "Hunky Chunky", "Primate Punch", "Gorilla Gone" },
};
static const char *const kGunNames[5] = { "Coconut Shooter", "Peanut Popguns", "Grape Shooter", "Feather Bow",
                                          "Pineapple Launcher" };
static const char *const kInstrumentNames[5] = { "Bongo Blast", "Guitar Gazump", "Trombone Tremor", "Saxophone Slam",
                                                 "Triangle Trample" };
static const char *const kFlagMoveNames[6] = { "Diving", "Orange Throwing", "Barrel Throwing", "Vine Swinging",
                                               "Fairy Camera", "Shockwave" };
static const char *const kLevelNames[8] = { "Jungle Japes", "Angry Aztec", "Frantic Factory", "Gloomy Galleon",
                                            "Fungi Forest", "Crystal Caves", "Creepy Castle", "Hideout Helm" };

void portRandoItemName(const RandoItem *it, char *out, u32 size) {
    u32 k = it->kong < 5 ? it->kong : 0;
    switch (it->type) {
    case RANDO_ITEM_KONG:
        snprintf(out, size, "%s", kKongNames[k]);
        return;
    case RANDO_ITEM_GB:
        snprintf(out, size, "Golden Banana");
        return;
    case RANDO_ITEM_BLUEPRINT:
        snprintf(out, size, "%s's Blueprint", kKongNames[k]);
        return;
    case RANDO_ITEM_FAIRY:
        snprintf(out, size, "Banana Fairy");
        return;
    case RANDO_ITEM_KEY:
        snprintf(out, size, "Key %d (%s)", (it->level & 7) + 1, kLevelNames[it->level & 7]);
        return;
    case RANDO_ITEM_CROWN:
        snprintf(out, size, "Battle Crown");
        return;
    case RANDO_ITEM_COMPANYCOIN:
        snprintf(out, size, it->kong ? "Rareware Coin" : "Nintendo Coin");
        return;
    case RANDO_ITEM_MEDAL:
        snprintf(out, size, "Banana Medal");
        return;
    case RANDO_ITEM_BEAN:
        snprintf(out, size, "Bean");
        return;
    case RANDO_ITEM_PEARL:
        snprintf(out, size, "Pearl");
        return;
    case RANDO_ITEM_RAINBOW:
        snprintf(out, size, "Rainbow Coin");
        return;
    case RANDO_ITEM_JUNK:
        snprintf(out, size, "Junk Item");
        return;
    case RANDO_ITEM_MOVE:
        switch (it->level) {
        case RANDO_MOVE_SPECIAL:
        case RANDO_MOVE_SPECIAL + 1:
        case RANDO_MOVE_SPECIAL + 2:
            snprintf(out, size, "%s", kSpecialNames[k][it->level - RANDO_MOVE_SPECIAL]);
            return;
        case RANDO_MOVE_SLAM:
            snprintf(out, size, "Progressive Slam");
            return;
        case RANDO_MOVE_GUN:
            snprintf(out, size, "%s", kGunNames[k]);
            return;
        case RANDO_MOVE_HOMING:
            snprintf(out, size, "Homing Ammo");
            return;
        case RANDO_MOVE_SNIPER:
            snprintf(out, size, "Sniper Scope");
            return;
        case RANDO_MOVE_BELT:
            snprintf(out, size, "Ammo Belt");
            return;
        case RANDO_MOVE_INSTRUMENT:
            snprintf(out, size, "%s", kInstrumentNames[k]);
            return;
        case RANDO_MOVE_UPGRADE:
            snprintf(out, size, "Instrument Upgrade");
            return;
        case RANDO_MOVE_FLAG:
            snprintf(out, size, "%s", kFlagMoveNames[it->kong < 6 ? it->kong : 0]);
            return;
        case RANDO_MOVE_CLIMBING:
            snprintf(out, size, "Climbing");
            return;
        case RANDO_MOVE_CAMERA_SHOCKWAVE:
            snprintf(out, size, "Fairy Camera and Shockwave");
            return;
        case RANDO_MOVE_CANNONS:
            snprintf(out, size, "Barrel Cannons");
            return;
        }
        break;
    }
    snprintf(out, size, "Nothing");
}

/* the page's notice of a received item (web/src/game/boot.ts Module.onRandoItem) */
EM_JS(void, port_rando_received, (const char *name), {
    if (Module.onRandoItem) {
        Module.onRandoItem(UTF8ToString(name));
    }
});

void portRandoAnnounce(const RandoItem *it) {
    char name[64];
    portRandoItemName(it, name, sizeof name);
    PORT_TRACE(PORT_TRACE_MAP, "rando: received %s", name);
    port_rando_received(name);
}

typedef struct {
    char *o;
    char *end;
    s32 first;
} JsonList;

static void appendChecked(const RandoLocation *l, void *arg) {
    JsonList *j = arg;
    if (j->end - j->o > 16) {
        j->o += snprintf(j->o, j->end - j->o, "%s%d", j->first ? "" : ",", l->location);
        j->first = 0;
    }
}

/* JSON for headless --rando-dump and the debug API: the derived inventory and the checked locations */
EMSCRIPTEN_KEEPALIVE const char *port_rando_state(void) {
    static char buf[8192];
    char *o = buf, *end = buf + sizeof buf;
    const RandoInventory *v;
    if (gRandoGame == NULL) {
        return "{\"active\":false}";
    }
    portRandoInventoryDirty();
    v = portRandoInventory();
    o += snprintf(o, end - o,
                  "{\"active\":true,\"blueprints\":[%d,%d,%d,%d,%d],\"keys\":%d,\"crowns\":%d,\"medals\":%d,"
                  "\"rainbowCoins\":%d,\"companyCoins\":%d,\"kongs\":%d,\"special\":[%d,%d,%d,%d,%d],\"slam\":%d,"
                  "\"belt\":%d,\"upgrades\":%d,\"guns\":%d,\"instruments\":%d,\"homing\":%d,\"sniper\":%d,"
                  "\"flagMoves\":%d,\"gbItems\":%d,\"junk\":%d,\"checked\":[",
                  v->blueprints[0], v->blueprints[1], v->blueprints[2], v->blueprints[3], v->blueprints[4], v->keys,
                  v->crowns, v->medals, v->rainbowCoins, v->companyCoins, v->kongs, v->special[0], v->special[1],
                  v->special[2], v->special[3], v->special[4], v->slam, v->belt, v->upgrades, v->guns,
                  v->instruments, v->homing, v->sniper, v->flagMoves, v->goldenBananas, v->junk);
    {
        JsonList checked;
        checked.o = o;
        checked.end = end;
        checked.first = 1;
        forEachChecked(appendChecked, &checked);
        o = checked.o;
    }
    {
        u8 f[31];
        s32 j;
        mapRandoMoveFields(f);
        o += snprintf(o, end - o, "],\"moveFields\":[");
        for (j = 0; j < 31; j++) {
            o += snprintf(o, end - o, "%s%d", j ? "," : "", f[j]);
        }
    }
    o += snprintf(o, end - o, "],\"objects\":[");
    {
        static s32 objs[64 * 5];
        s32 n = mapRandoObjects(objs, 64), j;
        for (j = 0; j < n && end - o > 64; j++) {
            o += snprintf(o, end - o, "%s[%d,%d,%d,%d,%d]", j ? "," : "", objs[j * 5], objs[j * 5 + 1],
                          objs[j * 5 + 2], objs[j * 5 + 3], objs[j * 5 + 4]);
        }
    }
    snprintf(o, end - o, "]}");
    return buf;
}

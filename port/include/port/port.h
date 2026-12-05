#ifndef PORT_PORT_H
#define PORT_PORT_H

/* Shared by game TUs (force-included via prelude.h, which defines PORT_GAME_TU) and port TUs.
 * Only ultratypes are assumed; no libc headers in game TUs. */
#ifndef PORT_GAME_TU
#include <stddef.h> /* musl size_t (unsigned long) must win over ultratypes' unsigned int */
#ifndef _SIZE_T_DEF
#define _SIZE_T_DEF
#endif
#endif
#include <PR/ultratypes.h>

/* ---- memory model: low 8 MB of wasm memory is RDRAM, mapped 1:1 ---- */
#define K0_HOST(a) ((void *)((u32)(a) & 0x1FFFFFFFu))
#define PORT_PTR_MIN 0x00024000u
#define PORT_GAME_LIMIT 0x01000000u
#define PORT_IS_PTR(x) ((((u32)(x)) - 0x80000000u) < 0x20000000u || (((u32)(x)) >= PORT_PTR_MIN && ((u32)(x)) < PORT_GAME_LIMIT))

u32 portHostAddr(u32 a);

/* ---- endianness ---- */
#define PORT_BE16(x) ((u16)__builtin_bswap16((u16)(x)))
#define PORT_BE32(x) ((u32)__builtin_bswap32((u32)(x)))
#define PORT_BE64(x) ((u64)__builtin_bswap64((u64)(x)))

static inline u16 portReadBE16(const void *p) {
    const u8 *b = (const u8 *)p;
    return (u16)((b[0] << 8) | b[1]);
}
static inline u32 portReadBE32(const void *p) {
    const u8 *b = (const u8 *)p;
    return ((u32)b[0] << 24) | ((u32)b[1] << 16) | ((u32)b[2] << 8) | (u32)b[3];
}
static inline u64 portReadBE64(const void *p) {
    return ((u64)portReadBE32(p) << 32) | portReadBE32((const u8 *)p + 4);
}
void portSwap16(void *p, u32 count);
void portSwap32(void *p, u32 count);

/* ---- threading ---- */
void portIdleWait(void);

/* ---- overlays ---- */
void portOverlayActivate(u8 overlayId);
void portOverlayEntry(void);

/* ---- asset / audio endianness ---- */
void portAssetSwap(s32 table, s32 index, void *buffer, u32 size);
void portAssetQueued(s32 slot, s32 table, s32 index, void *buffer, u32 size);
void portAssetDrained(s32 slot);
void portSwapCollisionTris(void *tris, u32 size);
void portSwapBankFile(void *ctl);
void portSwapSeqHeader(void *hdr);

/* ---- framebuffer coherence ---- */
void portGfxCpuWrote(const void *p, u32 len);
void portGfxSyncRdram(const void *p, u32 len);
/* GPU-side versions of the effects that build their image from a framebuffer read (issue #35): what the buffer
 * the game just filled is a copy of. The port keeps the same pixels at render scale beside it and draws them
 * instead of the buffer's 320x240 texels; the buffer itself is only read. */
void portGfxFbSnapshot(const void *dst, const void *src, u32 len);
/* dst is `cols` x `rows` tiles of `tileW` x `tileH` sepia texels from (x, y) of framebuffer src */
void portGfxFbSepia(const void *dst, const void *src, s32 x, s32 y, s32 cols, s32 rows, s32 tileW, s32 tileH);
void portGfxFbLerpWhite(const void *dst, const void *src, u32 len, f32 t); /* dst is src faded towards white by t */

/* ---- io registers ---- */
u32 portIoRead(u32 reg);
void portIoWrite(u32 reg, u32 value);

/* ---- widescreen ---- */
/* x span of the displayed wide image in the game's pixels (its 4:3 image covers 0..VI width); 0 when not wide.
 * Wide means the side areas are open, so the game's overscan border shows scene too: everything in this span is seen. */
int portGfxWideSpanX(f32 *left, f32 *right);
f32 portGfxWideHalfYaw(f32 halfYawDeg, f32 widen); /* half-FOV whose tangent is widen times as large */
void portGfxWideClipX(s16 *left, s16 *right); /* screen x bounds reaching the image edge move out to the wide edge */
/* G_NOOP tag: the renderer blacks the colour image being drawn left and right of the current scissor, as the N64
 * shows it, though the side areas and the overscan border are open (the screen wipe's 4:3 capture would otherwise
 * sit beside live scene and spill its tiles past the scissor) */
#define PORT_GFX_BLANK_SIDES 0x57494445u /* "WIDE" */

/* ---- draw distance (port/src/main.c; --drawdist, ?drawdist=) ---- */
extern f32 gPortDrawDistance; /* object draw distance / enemy spawn range multiplier, capped at the far clip; 1 = N64 */

/* ---- debug trace (port/src/debug.c) ---- */
#define PORT_TRACE_MAP 0x1u   /* map transitions */
#define PORT_TRACE_CAM 0x2u   /* camera path start/end */
#define PORT_TRACE_ACTOR 0x4u /* actor spawn/despawn (noisy) */
extern u32 gPortTraceMask;
void portTrace(u32 cat, const char *fmt, ...);
#define PORT_TRACE(cat, ...) do { if (gPortTraceMask & (cat)) portTrace((cat), __VA_ARGS__); } while (0)

/* ---- quicksave resume point (port/src/qs.c; captured and applied by game code) ---- */
typedef struct {
    s32 pending;   /* set by port_resume_request; the game clears it when it starts the resume */
    s32 slot;      /* EEPROM file slot (gEepromCurrentSlot) */
    s32 kong;      /* gPlayerCharacterId[0], 0..4 */
    s32 map;
    s32 exit;
    s32 hasPos;    /* 1: x/y/z/yaw replace the exit's spawn point */
    f32 x, y, z;
    s32 yaw;       /* 0..4095 */
    s32 spawnArmed; /* game-internal: the position override survives until mapRequestTransition loads the map */
} PortResumePoint;
extern PortResumePoint gPortResume;
/* gSavedSlotSpawnFlags (spawn override flags) bit set by a resume spawn: playerWarpToSpawnPoint faces gSavedSlotSpawnYaw exactly */
#define PORT_SPAWN_EXACT_YAW 0x4000
s32 mapCaptureResumePoint(PortResumePoint *out, const char **reason); /* src/global/3C10.c */
void menuStartGameAtResume(void);                                      /* src/global/117190.c */

/* ---- level progress for the web menu (port/src/progress.c; filled by game code) ---- */
typedef struct {
    s16 goldenBananas; /* KongInventory.goldenBananas[world], of 5; -1: none in this level */
    s16 bananas;       /* coloredBananas + bananasDelivered of the world, of 100; -1: none */
    s8 medal;          /* banana medal flag; -1: none */
    s8 blueprint;      /* 0 missing, 1 found, 2 turned in; -1: none */
} PortKongProgress;
typedef struct {
    s32 world; /* mapGetHubWorldIndex(map, 1): 0-6 Japes..Castle, 7 Isles (and lobbies), 8 Helm */
    s32 kong;  /* gPlayerCharacterId[0] when 0..4, else -1 */
    PortKongProgress kongs[5]; /* DK, Diddy, Lanky, Tiny, Chunky */
    s32 fairies, fairiesTotal;
    s32 crowns, crownsTotal;
    s32 keys, keysTotal;
} PortLevelProgress;
s32 mapCaptureLevelProgress(PortLevelProgress *out, const char **reason); /* src/global/3C10.c */

/* ---- dashboard save (port/src/save.c, progress.c; filled and driven by game code) ---- */
typedef struct {
    s32 slot, percent, goldenBananas, keys, crowns, medals, fairies, blueprints, kongs, playSeconds;
} PortSaveSummary;
s32 mapCaptureSaveSummary(PortSaveSummary *out, const char **reason); /* src/global/3C10.c */
extern s32 gPortSaveRequest;  /* Esc menu exit: mainThreadLoop runs eepromSavePlayerData once (src/global/450.c) */
extern s32 gPortEepromQueued; /* EEPROM thread commands sent and not yet finished (src/global/104F0.c) */

/* ---- kong swap (web settings; the dpad-kong-swap patch) ---- */
extern s32 gPortKongSwap; /* 1: D-pad Left/Right swaps to an unlocked kong (src/global/CEAE0.c); switchable live */

/* ---- Disco Chunky (web settings; the disco-chunky patch) ---- */
extern s32 gPortDiscoChunky; /* 1: Chunky uses model 0xE (afro, disco suit) instead of 0xC (src/global/CC800.c); switchable live */

/* ---- Kong model registry (web setting "Kong smoothing"; the kong-model-registry patch) ----
 * The renderer smooths the Kong models' lit triangles (actor table 5 entries 0-15, Disco Chunky included) when
 * the setting is on, and it only sees display lists: these name a model's vertex block, the one an actor display
 * list binds to segment 3, as it enters and leaves the model cache. Port state only; no RDRAM is touched. */
void portGfxKongModelLoaded(const void *vertices); /* src/global/17B90_anim_controller.c */
void portGfxKongModelFreed(const void *vertices);
void portGfxKongRegistryClear(void); /* actorInit (src/global/7CA80_actor_manager.c): the cache is emptied */

/* ---- right-stick camera (web settings; port/src/input.c, the right-stick-camera patch) ---- */
extern s32 gPortStickCamera;  /* 1: gamepad right stick turns/tilts the camera, D-pad = C buttons, LB/RB add D-pad Left/Right */
extern s32 gPortCameraSpeed;  /* 1..10; 5 = the C-button turn rate at full tilt */
extern s32 gPortCameraInvert; /* bit 0: horizontal, bit 1: vertical */
extern s32 gPortCameraStickX; /* right stick this poll, -80..80 after invert; 0 when the setting is off or no gamepad */
extern s32 gPortCameraStickY; /* up positive */

/* ---- audio output rate and 3D sound (port/src/audio/spatial.c, hrtf.c; --audio-rate, --hrtf, web settings) ---- */
extern s32 gPortAudioRate; /* synthesizer and AI rate: 22050 (N64) or 44100; fixed at boot, restored by a quickload */
extern s32 gPortAudioHrtf; /* 1: positional sound effects are rendered binaurally (headphones); switchable live */
/* the synthesizer's heap at 44100: the game's 0x7BD80 bytes are full at 22050, 44100 needs 0x93200 */
#define PORT_AUDIO_HEAP44_SIZE 0xB0000
extern u8 gPortAudioHeap44[PORT_AUDIO_HEAP44_SIZE];
/* Audio commands emitted around one voice's ENVMIXER (n_alEnvmixerPull) when it is rendered binaurally:
 * BEGIN snapshots the dry mix, END replaces the voice's (centre-panned) dry contribution by its HRTF render.
 * Opcodes 0x7E/0x7F have no handler in the game's ucode; only the port's HLE executes them. */
#define PORT_AOP_SPATIAL_BEGIN 0x7E
#define PORT_AOP_SPATIAL_END 0x7F
/* sfx code (src/global/7130.c): directions are relative to the camera; a packed direction of 0 means none */
void portSpatialReset(s32 enabled); /* start one sound's emitter sum; enabled 0: the sound stays plain stereo */
void portSpatialFlat(void);         /* the game centres this sound: no direction */
void portSpatialEmitter(f32 sinAz, f32 cosAz, f32 dx, f32 dy, f32 dz, f32 fdx, f32 fdy, f32 fdz, f32 level);
u32 portSpatialResult(void);        /* level-weighted direction of the emitters since the reset */
/* one emitter: game azimuth (radians from the camera yaw, + = left) and source / focus minus camera */
u32 portSpatialAt(f32 az, f32 dx, f32 dy, f32 dz, f32 fdx, f32 fdy, f32 fdz);
void portSpatialPending(u32 dir);   /* direction for the next n_alSndpPlay; reset to 0 after the call */
struct GfSndState;
void n_alSndpSetSpatial(struct GfSndState *state, u32 dir); /* src/global/13A7A0.c: (re)bind a playing sound */
/* sound player (src/global/13A7A0.c) and synthesizer (src/global/1435C0.c) */
u32 portSpatialTakePending(void);
void portSpatialBind(void *voice, u32 dir); /* ALVoice of a sound state; 0 unbinds */
u32 portSpatialOf(void *voice);
s32 portSpatialPan(void *voice, s32 pan);   /* 0x40 for a voice rendered binaurally (it is mixed centred) */
void portSpatialVoiceStart(void *pvoice);   /* a physical voice starts a new sound: its filter history resets */
u32 portSpatialEnvmix(void *pvoice, void *voice, s32 *retarget); /* END command word, 0: plain envmixer */

/* ---- DK64-Randomizer seeds (port/src/rando.c; web/src/game/rando/; the randomizer patches) ---- */
#include "port/rando.h"
extern const RandoGame *gRandoGame; /* NULL: no seed loaded (vanilla) */
const RandoLocation *portRandoLocationByFlag(s32 flag);
const RandoLocation *portRandoLocationByObject(s32 map, s32 objectId);
const RandoLocation *portRandoLocations(u32 *count);
const RandoItem *portRandoStartItems(u32 *count);
s32 portRandoExitRemap(s32 container, s32 *map, s32 *exit); /* the seed's level order; 1 when remapped */
void portRandoEnemy(s32 map, u8 *spawner);            /* the enemy rando's enemy into a spawner record */
s32 portRandoHint(s32 index, char *out, u32 size);    /* the seed's Wrinkly text `index`; 0: no hints */
void *portRandoSpawners(s32 map, void *data);        /* the kasplat rando's rewrite of a map's spawners, or NULL */
void portRandoSpawnersDone(void *rewritten);
s32 portRandoAssetSize(s32 table, s32 index, s32 size); /* src/global/6AD90 assetLoad: room for the seed's rewrite */
void portRandoAssetRewrite(s32 table, s32 index, void *buf, u32 size); /* the CB and coin rando's setup and paths */
s32 spawnNodeRandoList(s32 *out, s32 max); /* src/global/1295B0_spawn_nodes.c: the map's spawners: id, entry, x, y, z */
const u32 *portRandoFingerprint(void); /* first 16 bytes of the block's SHA-256, as 4 big-endian words */
const u8 *portRandoHash(void);         /* the seed's display hash digits */
const RandoInventory *portRandoInventory(void); /* the file's shuffled items, derived from its checked locations */
void portRandoInventoryDirty(void);    /* a location flag changed, or another file's flags were loaded */
s32 portRandoLocationChecked(const RandoLocation *l);
/* the EEPROM image's seed area (src/global/104F0_eeprom.c; eeprom: sEepromSlotBuffer) */
u32 portRandoEepromTailStart(void);    /* first byte of it; 0x800 without a seed */
s32 portRandoEepromBind(u8 *eeprom, u32 usedEnd); /* 1: newly marked as the seed's */
void portRandoEepromClearSlot(u8 *eeprom, s32 slot);
u32 portRandoGbHigh(u8 *eeprom, s32 slot, s32 kong, s32 world);
void portRandoSetGbHigh(u8 *eeprom, s32 slot, s32 kong, s32 world, u32 high);
void portRandoFlagSet(s32 flag, s32 was, s32 now); /* src/global/135D30_flags.c flagSet, bank 0: gives the item */
s32 portRandoShuffled(u32 bit);                      /* RANDO_SHUF_*: the seed moves this type's items */
s32 portRandoLocationItemType(s32 flag);             /* RANDO_ITEM_* at the location of `flag`; -1: no location */
s32 portRandoItemModel(const RandoItem *it);         /* setup object model that shows it; -1: none */
s32 portRandoItemActor(const RandoItem *it);         /* pickup actor that shows it; 0: none */
void portRandoObjectModel(s32 map, s32 objectId, s16 *modelType, f32 *scale); /* a setup object's shown item */
const RandoLocation *portRandoShopOffer(s32 placement); /* an unbought, non-empty shop slot; NULL: none */
s32 portRandoShopPrice(const RandoLocation *l);       /* coins it costs now (progressive moves: tier price) */
void portRandoShopBuy(const RandoLocation *l);        /* marks it bought and gives its item */
void portRandoItemName(const RandoItem *it, char *out, u32 size);
void portRandoAnnounce(const RandoItem *it);          /* the page's "received" notice */
/* src/global/112080_resource_parse.c: a dialogue line the text tables don't have, queued as kindIndex RES_PORT_TEXT */
#define RES_PORT_TEXT 0xFF
void resSetPortText(const char *text);
/* game side (src/global/3C10_map_transition.c) */
void mapRandoApplyGoals(void);                       /* the seed's B. Locker and Troff 'n' Scoff counts */
void mapRandoRefreshMoves(void);                     /* the held moves into the vanilla inventory fields and flags */
void mapRandoNewFile(void);                          /* a never-saved file's starting state */
s32 mapSpecialMoveHeld(u8 moveLevel, s32 special);  /* KongInventory.moveLevel holds special move 1..3 */
s32 mapHasFairyCamera(void);
s32 mapHasShockwave(void);
s32 mapKongOwned(s32 kong);                          /* the kong is playable */
s32 mapRandoObjects(s32 *out, s32 max);              /* the map's seed-location objects: id, model, x, y, z */
void mapRandoMoveFields(u8 out[31]);                 /* the kong rows' move fields, melons, coins (--rando-dump) */
s32 mapRandoCollectables(s32 *out, s32 max);         /* the map's CBs and coins: type, x, y, z (--rando-dump) */
void mapRandoLevelCounts(s32 out[8]);                /* counted CBs and coins per level (--rando-dump) */
void mapRandoSetupCounts(s32 map, s32 out[4]);       /* a map's setup: CBs, coins, level, balloons (--rando-dump) */
void mapRandoDebugReward(s32 flag, s32 spawn);       /* headless --rando-poke: a location's reward without playing */
void portRandoPoke(s32 flag, s32 spawn);             /* headless: queue one for the game thread */
s32 portRandoTakePoke(s32 *spawn);                   /* src/global/450_main_loop.c: the queued flag, -1 if none */
void portRandoPokeCoins(s32 n);                      /* headless --rando-coins: coins for every kong */
s32 portRandoTakePokeCoins(void);                    /* src/global/450_main_loop.c: the queued coins, 0 if none */
void portRandoPokeWarp(s32 map, s32 exit);           /* headless --rando-warp: a map transition */
s32 portRandoTakePokeWarp(s32 *exit);                /* src/global/450_main_loop.c: the queued map, -1 if none */
/* src/global/F9450_grid_nodes.c: what receiving an item does (the counters and effects it isn't derived for) */
void gridRandoGive(u8 playerIndex, const RandoItem *item);
s32 flagMapObjectLookup(s32 map, s32 id);            /* src/global/135D30_flags.c gMapObjectFlags; -1: none */
s32 flagLookupForMapObject(s16 map, s16 id, s32 *found); /* what flagSetForMapObject would set */

#endif

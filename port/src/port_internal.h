#ifndef PORT_INTERNAL_H
#define PORT_INTERNAL_H
#include "port/ultra.h"
#include <stdio.h>
#include <stdlib.h>

#define PORT_VI_HZ_NUM 60000
#define PORT_CPU_HZ 46875000ull
#define PORT_VI_PERIOD_MS 16.6834
#define PORT_CYCLES_PER_VI ((u64)(PORT_CPU_HZ * PORT_VI_PERIOD_MS / 1000.0))

_Noreturn void portAbort(const char *fmt, ...);
void portLog(const char *fmt, ...);
void portSetLastError(const char *msg);

/* threads (thread.c) */
void portThreadsInit(void);
void portRunUntilIdle(void);
int portInThread(void);
void portWakeViWaiters(void);
void portBlockCurrent(void *obj, int kind);
int portWakeOne(void *obj, int kind);
void portYieldToHigher(void);
#define PORT_WAIT_RECV 1
#define PORT_WAIT_SEND 2
#define PORT_WAIT_VI 3

/* events and time (event.c, time.c, vi.c) */
void portPostEvent(int ev);
void portTimeAdvanceTo(u64 t);
u64 portTimeNow(void);
void portTimersFire(u64 until);
u64 portTimersNextDue(void);
void portViTick(void);
extern void *gPortViCurrentFb;
extern void *gPortViPendingFb;
extern int gPortViBlack;
extern int gPortViSwapped;
extern u32 gPortViWidth;

/* sp.c */
int portSpRunPendingTasks(void);
void portGfxRunTask(OSTask *t);
void portAudioRunTask(OSTask *t);

/* gfx */
void portGfxInit(void);
int portGfxSetScale(int scale); /* 0 (auto) / 1..8; 0 on rejection; the next RSP task resizes the images */
int portGfxSetMsaa(int msaa);   /* 0/1/2/4/8 (1 = off); before gfxFbInit stores, after rebuilds; returns samples */
int portGfxMaxSamples(void);    /* GL_MAX_SAMPLES, 0 before gfxFbInit */
int portGfxSetAlphaToCoverage(int on); /* alpha-tested cutouts as sample coverage under MSAA; returns it in effect */
int portGfxSetMips(int on);     /* generated texture mips (trilinear) for 3D tiles; returns it in effect */
int portGfxSetAniso(int level); /* anisotropic filtering 0..16 (0/1 = off), clamped to the GPU's maximum */
int portGfxMaxAniso(void);      /* GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, 1 without the extension */
/* present pass options (gfx_fb.c), each returning the value in effect */
int portGfxSetDownsample(int mode); /* 0 = bilinear, 1 = area filter */
int portGfxSetSharpen(int amount);  /* CAS strength 0 (off) .. 10 */
int portGfxSetFxaa(int on);
int portGfxSetDither(int on); /* ordered dither in the pass that writes the canvas */
/* RDRAM verification of the GPU-side framebuffer effects (gfx.c): log a hash of every framebuffer-coherence
 * range the game touches; returns the state in effect */
int portGfxFbHashLog(int on);
int portGfxFbGpu(int on); /* 0: the effects use the RDRAM texels the CPU path wrote, as before issue #35 */
void portGfxPresent(void *fb, int black);
int portGfxPresentInterp(void); /* the in-between image due on this refresh, if new; 1 when presented */
void portGfxInterpTick(int ticks); /* refreshes of this animation frame (one per VI when unlocked), before its VIs */
void portGfxRunDeferred(void);  /* draws the in-between images still to come (gfx.c frame interpolation) */
int portGfxSetInterp(int level); /* 0 = 30 fps; 1, 2, 3 = up to 60, 120, 240 by interpolation; returns it */
int portGfxSetPerPixel(int on); /* shade and fog per fragment instead of per vertex; returns the value in effect */
int portGfxSetKongSmooth(int on); /* PN-triangle smoothing of the registered Kong models; returns it */
int portPaceRefreshesPerVi(void); /* display refreshes per VI when phase-locked (main.c), else 1 */

/* audio output (ai.c) */
void portAudioOutInit(void);

/* input.c */
void portInputPoll(void);
u16 portInputTakeTaps(void); /* buttons tapped since the last controller reads (osContGetReadData) */
extern OSContPad gPortPad;

/* rom (pi.c) */
u32 portRomSize(void);
void portRomCopy(void *dst, u32 romOff, u32 len);
u32 portRomRead32(u32 romOff);
void portRomRead(void *dst, u32 romOff, u32 len); /* any host buffer; aborts past the ROM end */

/* romfill.c; table in build/gen/rom_fill.c */
typedef struct { void *dst; u32 off; u32 size; u32 width; } PortRomFill; /* off: in the inflated stream; width>1: swap */
typedef struct { u32 seg; u32 streamSize; const PortRomFill *fills; u32 count; } PortRomFillSeg;
extern const PortRomFillSeg gPortRomFillSegs[];
extern const u32 gPortRomFillSegCount;
void portRomFill(void);

/* save.c */
void portSaveInit(void);
void portSaveWritten(void);
void portSaveFlushIfDue(double nowMs);
void portSaveSetPath(const char *path); /* --save-file, before portInit */

/* overlay.c */
void portOverlayInit(void);
const char *port_debug_stats(void);
const char *port_level_progress(void); /* progress.c */
const char *port_save_summary(void); /* progress.c */
const char *port_rando_state(void); /* rando.c */
extern u16 gPortHeadlessButtons;
extern s8 gPortHeadlessStickX, gPortHeadlessStickY;
extern int gPortAssetStrict;
extern int gPortAssetTrace;
extern int gPortCurrentOverlay;

/* debug.c */
extern u32 gPortStatVi, gPortStatFrames, gPortStatGfxTasks, gPortStatAudTasks;
void portAudioPeakFeed(const s16 *samples, u32 count);
void portAudioPeakTick(void);
extern int gPortTracePrint; /* headless --trace: echo trace events to stdout */

/* main.c */
void portInit(void);
void port_frame_step(double elapsedMs);
void portGenLayoutCheck(void);

/* quicksave (port/src/qs.c): host-only statics kept from the live session across a restore */
typedef struct { void *p; u32 n; } QsRange;
#define QS_RANGE(v) ((QsRange){ (void *)&(v), (u32)sizeof(v) })
/* keep-range collector output: portQsAdd aborts before writing past cap */
typedef struct { QsRange *r; int n, cap; } QsSink;
void portQsAdd(QsSink *s, QsRange r);
#define QS_KEEP(s, v) portQsAdd((s), QS_RANGE(v))
void portMainQsRanges(QsSink *out);
void portSaveQsRanges(QsSink *out);
void portInputQsRanges(QsSink *out);
void portAiQsRanges(QsSink *out);
void portDebugQsRanges(QsSink *out);
void portOverlayQsRanges(QsSink *out);
void gfxTmemQsRanges(QsSink *out);
void gfxBackendQsRanges(QsSink *out);
void portRandoQsRanges(QsSink *out);
int portRandoLoadFile(const char *path); /* rando.c, headless --rando */
void gfxBackendQsRestored(void);
int portThreadsQsEncode(void);
void portThreadsQsRestoreLive(void);
int portThreadsQsDecode(void);
#endif

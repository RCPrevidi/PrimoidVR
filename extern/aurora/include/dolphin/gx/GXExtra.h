#ifndef DOLPHIN_GXEXTRA_H
#define DOLPHIN_GXEXTRA_H
#ifdef TARGET_PC
#include <dolphin/gx/GXStruct.h>
#include <dolphin/types.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
  float r;
  float g;
  float b;
  float a;
} GXColorF32;

void GXDestroyTexObj(GXTexObj* obj);
void GXDestroyTlutObj(GXTlutObj* obj);
void GXDestroyCopyTex(void* dest);
void GXSetArrayBaseIndex(GXAttr attr, u32 base);
void GXSetPBR(GXBool enable);
void GXSetSDF(u8 edge);
void GXSetHudSample(u8 mode, f32 dyinX, f32 dyinY);
void GXSetClipPlane(GXBool enable, const f32 plane[4]);
void GXPortSetDepthPrepass(u8 pass);
enum {
  GX_PORT_PERF_GLASS_HALF_RATE = 1u << 0,
  GX_PORT_PERF_SMALL_MEASURE = 1u << 1,
  GX_PORT_PERF_BLEND_FOG = 1u << 2,
  GX_PORT_PERF_GUN_FIRST = 1u << 3,
  GX_PORT_PERF_COARSE_LOD = 1u << 4,
  GX_PORT_PERF_ALL = (1u << 5) - 1,
};
void GXPortSetPerformance(u32 flags);
u32 GXPortGetPerformance(void);
void GXSetDrawTag(u32 asset, u32 model, u32 material);
void GXPortSetDrawSerial(u32 serial);
void GXPortSetDrawIdMode(GXBool on);
u32 GXPortShaderDump(const char* dir);
void GXPortShaderOverrideDir(const char* dir);
void GXPortShaderReload(void);
void GXPortDrawLog(GXBool on);
u64 GXPortDrawShader(u32 serial);
GXBool GXPortShaderOverridden(u64 hash);
u32 GXPortCopySerial(void);
void GXPortRetainResident(const void* data, u32 size);
void GXPortReleaseResident(const void* data);
void GXCopyProbeFace(u32 face);
void GXSetPBRProbe(const f32 viewToProbe[3][3], f32 weight);
void GXSetPBRProbeEx(const f32 viewToProbe[3][3], f32 weight, f32 occlusionMin, f32 occlusionInvMax);
void GXSetPBRMaterial(const f32 emissive[3], const f32 backlight[3], f32 heightBlend, f32 mode, const f32 layer[5],
                      const f32 kind[6], const f32 up[3], f32 bareGain);
void GXCreatePBRCube(u32 id, u32 size, u32 mipCount, const void* texels, u32 length);
void GXDestroyPBRCube(u32 id);
void GXSetPBRCube(u32 id, const f32 params[4]);
GXBool GXPortBlendPBRCube(u32 dst, const u32* src, const f32* weights, u32 count);
void GXSetPBRAmbient(const f32 rows[6][3], f32 mode);
void GXCreatePBRVolume(u32 id, u32 sizeX, u32 sizeY, u32 sizeZ, const void* texels, u32 length);
void GXDestroyPBRVolume(u32 id);
void GXSetPBRVolume(u32 id, const f32 rows[6][4]);
typedef enum {
  GX_PBR_LIGHTMAP_BC6H_SFLOAT = 0,
  GX_PBR_LIGHTMAP_BC6H_UFLOAT = 1,
  GX_PBR_LIGHTMAP_RGBA16F = 2,
} GXPBRLightmapFormat;
GXBool GXPBRLightmapBC6HSupported(void);
u32 GXCreatePBRLightmap(u32 width, u32 height, u32 layers, GXPBRLightmapFormat format, const void* data, u32 size);
void GXDestroyPBRLightmap(u32 id);
void GXSetPBRLightmap(u32 id, const f32 rect[4], const f32 axes[3][3]);
void GXSetPBRLightmapAttr(GXAttr attr);
void GXSetPBRDebugView(u32 view);
void GXSetPBRCostTest(u32 test);
typedef struct {
  const char* name;
  float msPerFrame;
  float passesPerFrame;
} GXPortGpuTime;
void GXPortSetGpuTimes(GXBool on);
GXBool GXPortGpuTimesSupported(void);
u32 GXPortGetGpuTimes(GXPortGpuTime* out, u32 max, float* totalMs, float* spanMs);
u32 GXGetPBRCostTest(void);
void GXSetPBRTone(const f32 rows[3][4]);
void GXSetPBRBrdfLut(const void* texels, u32 length);
void GXSetPBRLightSkip(u32 mask);
void GXSetPBRBakedLightModulation(const f32 rgb[3]);
void GXSetPBRBacklight(const f32 plane[4], const f32 backDir[3], f32 back, f32 top, f32 bindScale, f32 bindOffset);
void GXSetPBRShield(const f32 rows[8][4]);
void GXSetPBRLightHdr(GXLightID light, const f32 color[3], const f32 viewPos[3], f32 r0, f32 r1, u32 falloff,
                      f32 widen, const f32 toLight[3], f32 coneScale, f32 coneBias);
void GXSetPBRLightScale(f32 diffuse, f32 f0, f32 alpha, GXBool alphaReplaces);
void GXSetPBRModelModulation(const f32 diffuse[4], const f32 incan[4], f32 coverage);
void GXSetPBRThermal(GXBool on, f32 x, f32 y, GXBool blended);
void GXSetColorMatrix(const f32 rows[3][3], GXBool glowOnly);

GXBool GXPortPostProcessScene(GXBool bloom, f32 threshold, const f32 tints[5][3], const f32 tone[3][4],
                              u32 gradeA, u32 gradeB, f32 gradeWeight, f32 exposure);
void GXPortPostCompositeAdd(const f32 rgba[4]);
void GXPortPostCompositeRadial(const f32 c0[4], const f32 c1[4], const f32 c2[4]);
void GXPortPostCompositeMultiply(const f32 rgb[3]);
typedef struct {
  f32 viewToWorld[3][4];
  f32 worldToVolume[3][4];
  f32 frustum[4];
  f32 depth[4];
  f32 fog[4];
  f32 shape[4];
  f32 noise[4];
  f32 colorB[4];
  f32 colorA[4];
  f32 tone[3][4];
  f32 lut[64];
  f32 regions[8][7][4];
  u32 regionCount;
  u32 pad[3];
  u32 volume;
} GXPortFogParams;
GXBool GXPortVolumetricFog(const GXPortFogParams* params);
void GXPortVolumetricFogEnd(void);
#define GX_PORT_PARTICLE_UNFOGGED 2
void GXPortSetParticleFog(GXBool on);
GXBool GXPortXRayPass(const f32 p[8][4], const f32 tone[3][4], const f32 depthRange[3]);
GXBool GXPortSetThermalLut(const u8* rgba, u32 size);
GXBool GXPortThermalPass(const f32 tone[3][4], const f32 v[4], const f32 r[4]);
GXBool GXPortThermalPostAvailable(void);
GXBool GXPortSceneHdr(GXBool on);
GXBool GXPortPauseSceneHdr(void);
void GXPortCopyScene(void* dest, GXBool clear);
void GXPortColorGradeLut(u32 id, const u8* rgba);
GXBool GXPortMeasureScene(f32 exposure);
GXBool GXPortFrameRadiance(f32 out[3], u32* serial);
void GXPortSetShadowCaster(GXBool on);
void GXPortSetShadowCasterOnly(GXBool on);
u8 GXPortGetShadowCasterMode();
void GXPortSetShadowFrame(const f32 worldToView[3][4], const f32 frustum[6], const f32 sunDir[3], f32 distance,
                          const f32 color[3]);
GXBool GXPortShadowBoxCasts(const f32 min[3], const f32 max[3]);
void GXPortGetShadowInfo(f32 sunDir[3], f32 color[3], f32* distance, f32 center[3], u32* casters);
GXBool GXPortRenderShadowMap(void);
void GXPortActorShadowCasters(u32 layer, const f32 clip[16]);
void GXPortActorShadowDecal(u32 layer, const f32 params[64]);
void GXPortActorShadowEnd(void);
GXBool GXPortActorShadowRender(void);
void GXPortShell(u32 mode, const f32* params);
void GXPortSetRoomLights(const f32* records, u32 count);
u32 GXPortGetRoomLights(f32 records[64 * 16]);

void GXColor4f32(float r, float g, float b, float a);

#ifdef __cplusplus
}
#endif
#ifdef __cplusplus
extern "C++" void GXCreatePBRVolumeOwned(u32 id, u32 sizeX, u32 sizeY, u32 sizeZ, void* owned);
#endif
#endif

#endif

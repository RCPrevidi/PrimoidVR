#ifndef DOLPHIN_GXAURORA_H
#define DOLPHIN_GXAURORA_H

#include <dolphin/types.h>

#if __cplusplus
extern "C" {
#endif

u8 AuroraSetCullMirrored(u8 mirrored);

#define GX_AURORA_LOAD_VIEWPORT_RENDER 0x0001

#define GX_AURORA_LOAD_SCISSOR_RENDER 0x0002

#define GX_AURORA_LOAD_PROJECTION_FULL 0x0003

#define GX_AURORA_LOAD_ARRAYBASE 0x0010

#define GX_AURORA_DEBUG_GROUP_PUSH 0x0020

#define GX_AURORA_DEBUG_GROUP_POP 0x0021

#define GX_AURORA_DEBUG_MARKER_INSERT 0x0022

#define GX_AURORA_SET_DRAW_SYNC 0x0023

#define GX_AURORA_LOAD_TEXOBJ 0x0030

#define GX_AURORA_LOAD_TLUT 0x0031

#define GX_AURORA_DESTROY_TEXOBJ 0x0032

#define GX_AURORA_DESTROY_TLUT 0x0033

#define GX_AURORA_DESTROY_COPY_TEX 0x0034

#define GX_AURORA_LOAD_COPY_SRC 0x0035

#define GX_AURORA_LOAD_COPY_DST 0x0036

#define GX_AURORA_LOAD_COPY_DEST 0x0037

#define GX_AURORA_REQUEST_DEPTH_SNAPSHOT 0x0038

#define GX_AURORA_BEGIN_OFFSCREEN 0x0039

#define GX_AURORA_END_OFFSCREEN 0x003A

#define GX_AURORA_DRAW_SIZED 0x0040

#define GX_AURORA_DRAW_INDEXED 0x0041

#define GX_AURORA_LOAD_ARRAY_BASE_INDEX 0x0042

#define GX_AURORA_SET_PBR 0x0043

#define GX_AURORA_COPY_PROBE_FACE 0x0044

#define GX_AURORA_SET_PBR_PROBE 0x0045

#define GX_AURORA_SET_PBR_MATERIAL 0x0046

#define GX_AURORA_CREATE_PBR_CUBE 0x0047
#define GX_AURORA_DESTROY_PBR_CUBE 0x0048
#define GX_AURORA_SET_PBR_CUBE 0x0049

#define GX_AURORA_SET_PBR_AMBIENT 0x004A

#define GX_AURORA_CREATE_PBR_VOLUME 0x004B
#define GX_AURORA_DESTROY_PBR_VOLUME 0x004C
#define GX_AURORA_SET_PBR_VOLUME 0x004D

#define GX_AURORA_CREATE_PBR_LIGHTMAP 0x0064
#define GX_AURORA_DESTROY_PBR_LIGHTMAP 0x0065
#define GX_AURORA_SET_PBR_LIGHTMAP 0x0066
#define GX_AURORA_SET_PBR_LIGHTMAP_ATTR 0x0067

#define GX_AURORA_SET_PBR_TONE 0x004E

#define GX_AURORA_SET_PBR_BRDF_LUT 0x0054

#define GX_AURORA_SET_SDF 0x004F

#define GX_AURORA_SET_HUD_SAMPLE 0x0068

#define GX_AURORA_SET_DRAW_TAG 0x0050

#define GX_AURORA_SET_PBR_LIGHT_SKIP 0x0051

#define GX_AURORA_SET_PBR_LIGHT_SCALE 0x0053

#define GX_AURORA_SET_PBR_MODEL_MODULATION 0x006D

#define GX_AURORA_PORT_POST_PROCESS 0x0052

#define GX_AURORA_SET_PBR_LIGHT_HDR 0x0056

#define GX_AURORA_SET_PBR_BAKED_LIGHT_MODULATION 0x0057

#define GX_AURORA_SET_PBR_BACKLIGHT 0x0058

#define GX_AURORA_SET_PBR_SHIELD 0x005D

#define GX_AURORA_PORT_VOLUMETRIC_FOG 0x0059

#define GX_AURORA_PORT_VOLUMETRIC_FOG_END 0x005A

#define GX_AURORA_PORT_DEPTH_PREPASS 0x0055

#define GX_AURORA_PORT_DRAW_SERIAL 0x005B

#define GX_AURORA_PORT_DRAW_ID_MODE 0x005C

#define GX_AURORA_RESIDENT_RETAIN 0x0060
#define GX_AURORA_RESIDENT_RELEASE 0x0061
#define GX_AURORA_RESIDENT_CALL_DL 0x0062

#define GX_AURORA_PORT_SHADOW_CASTER 0x005E
#define GX_AURORA_PORT_SHADOW_FRAME 0x005F
#define GX_AURORA_PORT_SHADOW_RENDER 0x0063
#define GX_AURORA_PORT_ROOM_LIGHTS 0x0069
#define GX_AURORA_PORT_PARTICLE_FOG 0x006A
#define GX_AURORA_PORT_XRAY 0x006B
#define GX_AURORA_PORT_THERMAL 0x006C
#define GX_AURORA_PORT_SCENE_HDR 0x006E
#define GX_AURORA_PORT_COPY_SCENE 0x006F
#define GX_AURORA_PORT_ACTOR_SHADOW 0x0070
#define GX_AURORA_SET_CLIP_PLANE 0x0071
#define GX_AURORA_PORT_SHELL 0x0072

#define GX_AURORA_SET_PBR_THERMAL 0x0073
#define GX_AURORA_SET_COLOR_MATRIX 0x0074

#define GX2_SET_POLYGON_OFFSET 0x1000

#define PRIMEDGUN_AURORA_SUBCMD_FIRST 0xF000
#define PRIMEDGUN_AURORA_SUBCMD_LAST 0xF0FF

#define GX_AURORA_STEREO_DRAW_ROUTE 0xF000

#define GX_AURORA_STEREO_HEAD_LOCKED_PLANE 0xF001

#define GX_AURORA_STEREO_SCREEN_TEX_MTX 0xF002

#define GX_AURORA_MAP_BATCH 0xF003

#define GX_AURORA_CALL_CACHED_DL 0xF004
#define GX_AURORA_FREE_GEOMETRY_SET 0xF005
#define GX_AURORA_STEREO_PLACEMENT_3D 0xF006
#define GX_AURORA_STEREO_EYE_MASK 0xF007


void GXPushDebugGroup(const char* label);

void GXPopDebugGroup();

void GXInsertDebugMarker(const char* label);

typedef enum _AuroraViewportPolicy {
  AURORA_VIEWPORT_FIT = 0,
  AURORA_VIEWPORT_STRETCH = 1,
  AURORA_VIEWPORT_NATIVE = 2,
} AuroraViewportPolicy;

void AuroraSetViewportPolicy(AuroraViewportPolicy policy);

void AuroraGetRenderSize(u32* width, u32* height);

void AuroraGXSync(void);

void GXSetViewportRender(f32 left, f32 top, f32 wd, f32 ht, f32 nearz, f32 farz);

void AuroraSetStereoDrawRoute(u32 route);

void AuroraSetStereoEyeMask(u32 mask);

void AuroraSetMapBatch(u8 enabled);

void AuroraCallCachedDisplayList(u32 set, const void* data, u32 nbytes);
void AuroraFreeGeometrySet(u32 set);

void AuroraSetStereoHeadLockedPlane(f32 tanHalfWidth, f32 tanHalfHeight, f32 distance);

void AuroraSetStereoScreenTexMtx(u32 texMtx, u32 pnMtx);

void AuroraSetStereoPlacement3D(f32 scale, f32 x, f32 y, f32 z);

void AuroraSetStereoPlacement3DFollowHead(f32 scale, f32 x, f32 y, f32 z, f32 headX, f32 headY, f32 headZ,
                                          f32 follow);

void GXSetScissorRender(u32 left, u32 top, u32 wd, u32 ht);

void GX2SetPolygonOffset(f32 mFrontOffset, f32 mFrontScale, f32 mBackOffset, f32 mBackScale, f32 mClamp);

void GXSetProjectionFull(const void* mtx);

void GXCreateFrameBuffer(u32 width, u32 height);

void GXRestoreFrameBuffer(void);

#if __cplusplus
}
#endif

#endif

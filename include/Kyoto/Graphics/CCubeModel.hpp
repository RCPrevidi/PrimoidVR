#ifndef _CCUBEMODEL
#define _CCUBEMODEL

#include "CCubeSurface.hpp"
#include "Kyoto/Graphics/CCubeMaterial.hpp"
#include "Kyoto/Math/CAABox.hpp"
#include "Kyoto/TToken.hpp"
#include <rstl/vector.hpp>
#ifdef TARGET_PC
#include <vector>
#endif

class IObjectStore;
class CTexture;
class CTransform4f;
class CCubeSurface;
class CStopwatch;

enum ESurfaceSelection {
  kSS_Unsorted,
  kSS_Sorted,
  kSS_All,
};

class CCubeModel {
public:
  class ModelInstance {
  public:
    ModelInstance(rstl::vector< void* >& surfaces, const void* materialData, const void* positions,
                  const void* normals, const void* colors, const void* uvs,
                  const void* packedTexCoords, uint positionsSize = 0, uint normalsSize = 0,
                  uint colorsSize = 0, uint texCoordsSize = 0, uint packedTexCoordsSize = 0)
    : x0_surfacePtrs(surfaces)
    , x4_materialData(materialData)
    , x8_positions(positions)
    , xc_normals(normals)
    , x10_colors(colors)
    , x14_texCoords(uvs)
    , x18_packedTexCoords(packedTexCoords)
    , x1c_positionsSize(positionsSize)
    , x20_normalsSize(normalsSize)
    , x24_colorsSize(colorsSize)
    , x28_texCoordsSize(texCoordsSize)
    , x2c_packedTexCoordsSize(packedTexCoordsSize) {}

    rstl::vector< void* >& Surfaces() { return x0_surfacePtrs; }
    const rstl::vector< void* >& GetSurfaces() const { return x0_surfacePtrs; }
    const void* GetMaterialPointer() const { return x4_materialData; }
    void SetMaterialPointer(const void* mat) { x4_materialData = mat; }
    const void* GetVertexPointer() const { return x8_positions; }
    const void* GetNormalPointer() const { return xc_normals; }
    const void* GetColorPointer() const { return x10_colors; }
    const void* GetTCPointer() const { return x14_texCoords; }
    const void* GetPackedTCPointer() const { return x18_packedTexCoords; }
    uint GetVertexSize() const { return x1c_positionsSize; }
    uint GetNormalSize() const { return x20_normalsSize; }
    uint GetColorSize() const { return x24_colorsSize; }
    uint GetTCSize() const { return x28_texCoordsSize; }
    uint GetPackedTCSize() const { return x2c_packedTexCoordsSize; }

  private:
    rstl::vector< void* >& x0_surfacePtrs;
    const void* x4_materialData;
    const void* x8_positions;
    const void* xc_normals;
    const void* x10_colors;
    const void* x14_texCoords;
    const void* x18_packedTexCoords;
    uint x1c_positionsSize;
    uint x20_normalsSize;
    uint x24_colorsSize;
    uint x28_texCoordsSize;
    uint x2c_packedTexCoordsSize;
  };
  CCubeModel(rstl::vector< void* >* surfaces, rstl::vector< TCachedToken< CTexture > >* textures,
             const void* materialData, const void* positions, const void* normals,
             const void* colors, const void* uvs, const void* compressedUvs, const CAABox& bounds,
             uchar visorFlags, bool texturesLoaded, uint idx, uint positionsSize = 0,
             uint normalsSize = 0, uint colorsSize = 0, uint texCoordsSize = 0,
             uint packedTexCoordsSize = 0);
  static void SetRenderModelBlack(bool v);
  static void SetModelWireframe(bool v);
  void UnlockTextures() const;
  void RemapMaterialData(const void* data, rstl::vector< TCachedToken< CTexture > >* texture);
  void DrawNormal(const float* positions, const float* normals, ESurfaceSelection which) const;
  static void DisableShadowMaps();
  static void EnableShadowMaps(const CTexture*, const CTransform4f&, unsigned char, unsigned char);
  static void SetNewPlayerPositionAndTime(const CVector3f&, const CStopwatch&);
  static void SetDrawingOccluders(bool);
  static void MakeTexturesFromMats(const void* data,
                                   rstl::vector< TCachedToken< CTexture > >& textures,
                                   IObjectStore& store, bool cache);

  const ModelInstance& GetModelInstance() const { return x0_instance; }
  bool AreTexturesLoaded() const { return !x40_24_loadTextures; }

  const void* GetPositions() const { return x0_instance.GetVertexPointer(); }
  const void* GetNormals() const { return x0_instance.GetNormalPointer(); }

  const CAABox& GetBoundingBox() const { return x20_bounds; }
  const CCubeSurface& GetNormalSurfaces() const { return x38_firstUnsorted; }
  const CCubeSurface& GetAlphaSurfaces() const { return x3c_firstSorted; }
  bool GetShouldDrawWorldFlag() const { return x40_25_visible; }
  void SetShouldDrawWorldFlag(bool shouldDraw) { x40_25_visible = shouldDraw; }
  uchar GetModelFlags() const { return x41_visorFlags; }
  static constexpr uchar kNbtNormals = 0x80;
  bool HasNbtNormals() const { return (x41_visorFlags & kNbtNormals) != 0; }
  static constexpr uchar kNbtNormals5 = 0x40;
  bool HasNbtNormals5() const { return (x41_visorFlags & kNbtNormals5) != 0; }
  uint NormalVecs() const { return HasNbtNormals5() ? 5 : HasNbtNormals() ? 3 : 1; }
  int GetModelIndex() const { return x44_idx; }

  CCubeMaterial GetMaterialByIndex(const int idx) const;
#ifdef TARGET_PC
  uint PortGeometrySet() const { return mPortGeometrySet; }
  void PortSetGeometrySet(uint set) { mPortGeometrySet = set; }
  bool PortCacheableGeometry() const { return mPortGeometrySet != 0 && mPortOwnArrays; }
  float PortSetPBRMaterial(const int idx, const float fade, const bool fadeReplaces,
                           const bool frameExposed, uint* cube = nullptr, const CModelFlags* drawFlags = nullptr) const;
  int PortReadPBRMaterial(const int idx, float values[19], uint* wrap = nullptr,
                          float lightScale[2] = nullptr, uint* cube = nullptr, float* shield = nullptr) const;
  uint PortMaterialCount() const;
  int PortLightmapSlot(const int idx) const;
  void PortSetFallbackGlow(const CCubeMaterial& material, int idx, bool frameExposed) const;
  static void PortOverridePBR(const CCubeModel* model, int material, int field, float value);
  static void PortClearPBROverrides();
  static void PortSetGlow(const float* rgb);
  static void PortSetKindParam(int slot, float value);
  static bool PortApplyKindParam(int slot, float value, f32* values) {
    if (slot < 0 || slot >= 4 || !(values[13] > 6.5f && values[13] < 7.5f)) {
      return false;
    }
    values[15 + slot] = value;
    return true;
  }
  static void PortSetSky(const float* rgb);
  static void PortSetChargeShell(float amount);
  static void PortSetGunHeat(float level);
  static void PortApplyGunHeat(bool on);
  static void PortSetIcy(bool active, const float dirGC[3], float t, float darkening = 1.f);
  static void PortSetIceShellIint(float iint);
  static void PortSetActiveVisor(int visor);
  static void PortTakeVisorSkipCounts(unsigned& visor, unsigned& shadow);
  static void PortSetThermalPass(int pass);
  static void PortTakeThermalSkipCounts(unsigned& cold, unsigned& hotDropped);
  static void PortSetDisintegration(float amount);
  struct PortInventoryPass {
    bool additive;
    float visor[4];
    float pulse;
    float coverage;
  };
  class PortInventoryScope {
  public:
    explicit PortInventoryScope(const PortInventoryPass& pass);
    ~PortInventoryScope();

  private:
    PortInventoryScope(const PortInventoryScope&);
    PortInventoryScope& operator=(const PortInventoryScope&);
  };
  static bool PortInventoryKind(float kind) { return kind > 35.5f && kind < 37.5f; }
  static void PortSetParticleDiffuse(const float* rgb);
  enum EPortInventoryDraw { kPID_Outside, kPID_Pbr, kPID_Tev };
  static EPortInventoryDraw PortInventoryDraw(bool active, const PortInventoryPass& pass, float kind, int trans,
                                              bool pbrAllowed, bool screenCopy) {
    if (!active || !PortInventoryKind(kind)) {
      return kPID_Outside;
    }
    const int passTrans = pass.additive ? CModelFlags::kT_Additive : CModelFlags::kT_Blend;
    return trans == passTrans && pbrAllowed && (kind > 36.5f || screenCopy) ? kPID_Pbr : kPID_Tev;
  }
  static CModelFlags PortDrawFlags(bool inventory, bool solidBlend, const CModelFlags& opaque,
                                   const CModelFlags& model) {
    if (inventory) {
      return opaque.DepthCompareUpdate(true, false);
    }
    return solidBlend ? opaque : model;
  }
  static bool PortInventoryModulation(const PortInventoryPass& pass, float diffuse[4], float incan[4],
                                      float& coverage) {
    static const float kPulseRed = 0.4f;
    static const float kPulseGreen = 0.1f;
    static const float kFullCoverage = 1e-5f;
    for (int i = 0; i < 4; ++i) {
      diffuse[i] = pass.additive ? 1.f : pass.visor[i];
      incan[i] = i == 3 ? 1.f : 0.f;
    }
    coverage = pass.coverage;
    if (!pass.additive) {
      return true;
    }
    if (!(pass.pulse > 0.f)) {
      return false;
    }
    const float full = pass.coverage - 1.f;
    if (full <= kFullCoverage && full >= -kFullCoverage) {
      incan[0] = kPulseRed * pass.pulse;
      incan[1] = kPulseGreen * pass.pulse;
    } else {
      diffuse[0] = kPulseRed * pass.pulse;
      diffuse[1] = kPulseGreen * pass.pulse;
      diffuse[2] = 0.f;
      diffuse[3] = pass.pulse;
    }
    return true;
  }
  void PortSetAssetId(uint id) { xPort_assetId = id; }
  uint PortAssetId() const { return xPort_assetId; }

  struct PortDraw {
    uint serial;
    const CCubeModel* model;
    uint asset;
    uint modelIndex;
    uint material;
    uint surface;
    uint flags;
    int floats;
    uint wrap;
    bool scaled;
    uint cube;
    float values[19];
    uint mode;
    float kind;
    bool pbr;
  };
  static void PortSetDrawLog(bool on);
  static void PortSetDrawIds(bool on);
  static bool PortDrawLogOn();
  static bool PortFindDraw(uint serial, PortDraw& out);
  static void PortLastFrameDraws(std::vector< PortDraw >& out);
  static const CCubeModel* PortFindModel(uint asset);
  static const char* PortRecordTag(int floats, uint wrap, bool scaled, uint cube);
  uint PortBeginDraw(const CCubeSurface& surface, bool pbr) const;
#endif
  void SetStaticArraysCurrent() const;
  void SetArraysCurrent() const;
  void SetSkinningArraysCurrent(const float* positions, const float* normals) const;
  void SetUsingPackedLightmaps(const bool use) const;
  static bool IsUsingPackedLightmaps() { return sUsingPackedLightmaps; }
  void DrawSurface(const CCubeSurface& surface, const CModelFlags& modelFlags) const;
  void DrawSurfaceWireframe(const CCubeSurface& surface) const;
  void DrawFlat(const float* positions, const float* normals, ESurfaceSelection which) const;
#ifdef TARGET_PC
  static void PortSetThermalOverride(float a, float b);
  static void PortSetThermalOverrideConstants(float x, float y);
  static void PortClearThermalOverride();
  static void PortSetBeamGlow(const CCubeModel* model, int beam, uint64_t mask);
  static void PortSetGlowMatrices(const CCubeModel* model, const float rows[2][3][3], const uint64_t masks[2]);
  void PortDrawFlatSplit(const float* positions, const float* normals, uint64_t mask, bool inMask, GXTexMapID glowMap,
                         const CTexture* fallback, void (*glowSet)(bool has, void* ctx), void* ctx) const;
  static void PortGetThermalOverride(bool& on, float& x, float& y);
  static void PortRestoreThermalOverride(bool on, float x, float y);
  void PortDrawThermalHotNode(const CModelFlags& flags, ESurfaceSelection which) const;
  static bool PortThermalOverrideActive();
  bool PortThermalOverrideSurface(const CCubeSurface& surface) const;
  void PortDrawThermalOverride(const float* positions, const float* normals, const CModelFlags& flags,
                               ESurfaceSelection which) const;
  static bool sPortThermalSplit;
  static bool sPortUnbaked;
#endif
  bool TryLockTextures() const;
  void Draw(const CModelFlags& flags) const;
  void Draw(const float* positions, const float* normals, const CModelFlags& flags) const;
  void DrawNormal(const CModelFlags& flags) const;
  void DrawAlpha(const CModelFlags& flags) const;
  void DrawSurfaces(const CModelFlags& flags) const;
  void DrawNormalSurfaces(const CModelFlags& flags) const;
  void DrawAlphaSurfaces(const CModelFlags& flags) const;

  rstl::vector< TCachedToken< CTexture > >& GetTextures() const { return *x1c_textures; };

private:
  ModelInstance x0_instance;
  rstl::vector< TCachedToken< CTexture > >* x1c_textures;
  CAABox x20_bounds;
  CCubeSurface x38_firstUnsorted;
  CCubeSurface x3c_firstSorted;
  mutable bool x40_24_loadTextures : 1;
  bool x40_25_visible : 1;
  uchar x41_visorFlags;
  int x44_idx;
#ifdef TARGET_PC
  uint mPortGeometrySet = 0;
  mutable bool mPortOwnArrays = false;
#endif
#ifdef TARGET_PC
  uint xPort_assetId = 0;
#endif

  static bool sUsingPackedLightmaps;
};

#endif

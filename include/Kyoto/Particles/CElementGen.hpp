#ifndef _CELEMENTGEN
#define _CELEMENTGEN

#include "types.h"

#include "Kyoto/Particles/CPortParticleVars.hpp"
#include "Kyoto/CRandom16.hpp"
#include "Kyoto/Graphics/CColor.hpp"
#include "Kyoto/Graphics/CLight.hpp"
#include "Kyoto/Math/CAABox.hpp"
#include "Kyoto/Math/CMatrix3f.hpp"
#include "Kyoto/Math/CQuaternion.hpp"
#include "Kyoto/Math/CTransform4f.hpp"
#include "Kyoto/Math/CVector3f.hpp"
#include "Kyoto/Particles/CParticleGen.hpp"
#include "Kyoto/TToken.hpp"

class CGenDescription;
class CSwooshDescription;
class CModVectorElement;

#pragma cpp_extensions on
#ifdef TARGET_PC
#include "Kyoto/Particles/CGenDescription.hpp"
#include "Kyoto/Particles/CPortVfxConstants.hpp"
#include "Kyoto/Particles/PortParticleMath.hpp"
#include <utility>
#include <vector>
struct CPortVfxMeshBatch;
#endif

class CElementGen : public CParticleGen {
public:
  struct CParticleListItem {
    ushort x0_partIdx;
    CVector3f x4_viewPoint;

    explicit CParticleListItem(short partIdx, const CVector3f& viewPoint)
    : x0_partIdx(partIdx), x4_viewPoint(viewPoint) {}
  };

  struct CTexturedParticleListItem {
    ushort x0_texMapIdx;
    ushort x2_partIdx;
    CVector3f x4_viewPoint;

    explicit CTexturedParticleListItem(short texMapIdx, short partIdx, const CVector3f& viewPoint)
    : x0_texMapIdx(texMapIdx), x2_partIdx(partIdx), x4_viewPoint(viewPoint) {}
  };

  enum EModelOrientationType {
    kMOT_Normal,
    kMOT_One,
  };
  enum EOptionalSystemFlags {
    kOSF_None,
    kOSF_One,
    kOSF_Two,
  };
  enum LightType {
    kLT_None = 0,
    kLT_Custom = 1,
    kLT_Directional = 2,
    kLT_Spot = 3,
  };
  struct CParticle {
    int x0_endFrame;
    CVector3f x4_pos;
    CVector3f x10_prevPos;
    CVector3f x1c_vel;
    int x28_startFrame;
    float x2c_lineLengthOrSize;
    float x30_lineWidthOrRota;
    CColor x34_color;
#ifdef TARGET_PC
    uint xPortSeed;
    float xPortSsze;
    float xPortIten;
    float xPortColor[4];
    float xPortVpmt[4][4];
    CVector3f xPortLaunchDir;
    SPortKeep xPortKeep;
    CVector3f xPortOvec;
#endif

    CParticle()
    : x4_pos(CVector3f::Zero())
    , x10_prevPos(x4_pos)
    , x1c_vel(x10_prevPos)
    , x34_color(static_cast< u8 >(0xFF), 0x00, 0xFF, 0xFF)
#ifdef TARGET_PC
    , xPortSeed(0)
    , xPortSsze(0.f)
    , xPortIten(1.f)
    , xPortColor{1.f, 1.f, 1.f, 1.f}
    , xPortVpmt{}
    , xPortLaunchDir(CVector3f::Zero())
    , xPortKeep{}
    , xPortOvec(CVector3f::Zero())
#endif
    {}
  };
  struct CAdvancedValues {
#ifdef TARGET_PC
    float values[13] = {};
#else
    float values[8];
#endif
  };

  CElementGen();
  CElementGen(TToken< CGenDescription >, EModelOrientationType = kMOT_Normal,
              EOptionalSystemFlags = kOSF_One);
  ~CElementGen() override;

  virtual const bool Update(double) override;
  virtual void Render() override;
  virtual void SetOrientation(const CTransform4f& orientation) override;
  virtual void SetTranslation(const CVector3f& translation) override;
  virtual void SetGlobalOrientation(const CTransform4f& orientation) override;
  virtual void SetGlobalTranslation(const CVector3f& translation) override;
  virtual void SetGlobalScale(const CVector3f& scale) override;
  virtual void SetLocalScale(const CVector3f& scale) override;
  virtual void SetParticleEmission(const bool emission) override;
#ifdef TARGET_PC
  void ShutdownEffect() override;
  void PortDoShutdownBehavior(u32 mode) override;
  u32 PortOwnShutdownMode() const override;
  void PortInheritShutdownMode(CParticleGen* child) const;
  void PortSetSpawnSpread(const CVector3f& spread, const CVector3f& origin) override;
  float PortShutdownTimeRemaining() const;
  void PortVisibilityQuery();
  float PortVisibility() const { return xPortVisibility; }
#endif
  virtual void SetModulationColor(const CColor& col) override;
  virtual void SetGeneratorRate(float rate) override;
#ifdef TARGET_PC
  virtual const CTransform4f& GetOrientation() const override {
    return xPortIntFrame ? xPortExtOrientation : x1d8_orientation;
  }
  virtual const CVector3f& GetTranslation() const override {
    return xPortIntFrame ? xPortExtTranslation : xdc_translation;
  }
#else
  virtual const CTransform4f& GetOrientation() const override { return x1d8_orientation; }
  virtual const CVector3f& GetTranslation() const override { return xdc_translation; }
#endif
  virtual const CTransform4f& GetGlobalOrientation() const override;
  virtual const CVector3f& GetGlobalTranslation() const override;
  virtual const CVector3f& GetGlobalScale() const override { return x100_globalScale; }
  virtual float GetGeneratorRate() const override;
  virtual bool GetParticleEmission() const override;
  virtual const CColor& GetModulationColor() const override;
  virtual bool IsSystemDeletable() const override;
  virtual rstl::optional_object< CAABox > GetBounds() const override;
  virtual int GetParticleCount() const override { return x25c_activeParticleCount; }
  virtual bool SystemHasLight() const override;
  virtual CLight GetLight() const override;
  virtual void DestroyParticles() override;
  virtual uint Get4CharId() const override;
#ifdef TARGET_PC
  uint PortFxAsset() const override;
  void PortFxDescribe(PortFxInfo& out) const override;
#endif
  int GetMaxParticles() const { return x90_MAXP; }
  void SetZTest(bool enabled) { x26c_28_zTest = enabled; }
  rstl::vector< CParticle >& Particles() { return x30_particles; }
  const rstl::vector< CParticle >& GetParticles() const { return x30_particles; }
  int GetEmitterTime() const;
  int GetSystemCount();
  void EndLifetime();
  void ForceParticleCreation(int amount);

  bool InternalUpdate(double dt);
  void UpdateLightParameters();
  void UpdateAdvanceAccessParameters(int, int, bool spawn = false);
  bool UpdateVelocitySource(int, int, CParticle&);
  void UpdateExistingParticles();
  void CreateNewParticles(int);
  void UpdatePSTranslationAndOrientation();
  CElementGen* ConstructChildParticleSystem(TToken< CGenDescription >) const;
  void UpdateChildParticleSystems(double);
  void RenderModels();
  void RenderLines();
  void RenderParticlesIndirectTexture();
  static void RenderParticlesFlameThrower(CElementGen* const* gens, int count);
  void RenderParticles();
  void RenderBasicParticlesRotNoTS(const CTransform4f&);
  void RenderBasicParticlesNoRotNoTS(const CTransform4f&);
  void RenderBasicParticlesRotTS(const CTransform4f&);
  void RenderBasicParticlesNoRotTS(const CTransform4f&);
  int GetParticleCountAll() const;
  int GetParticleCountAllInternal() const;
  void AccumulateBounds(const CVector3f&, float);
  void BuildParticleSystemBounds();

  int GetNumActiveChildParticles() const;
  CParticleGen* GetActiveChildParticle(int index) const;
  int GetCumulativeParticleCount() const { return x260_cumulativeParticles; }
  bool IsIndirectTextured()
      const;
  void SetExternalVar(int index, float val);
#ifdef TARGET_PC
  const float* PortExternalVars() const { return xPortExternalSet ? x9c_externalVars : nullptr; }
#endif
  float GetExternalVar(int index) const;

  static void Initialize();
  static void ShutDown();

  void SetGlobalOrientAndTrans(const CTransform4f& xf);
  void SetLeaveLightsEnabledForModelRender(bool b) { x26d_26_modelsUseLights = b; }

  static void SetSubtractBlend(bool subtract) { sSubtractBlend = subtract; }
  static void SetMoveRedToAlphaBuffer(const bool move) { sMoveRedToAlphaBuffer = move; }

  static void SetGlobalSeed(const ushort seed) { sSeed = seed; }

#ifdef TARGET_PC
  struct CPortNestedLightSnapshot {
    const CParticleGen* generator;
    CVector3f origin;
    CLight light;
  };
  static bool PortHasNestedLightSnapshotFor(
      const std::vector< CPortNestedLightSnapshot >& snapshots, const CParticleGen* generator) {
    for (const CPortNestedLightSnapshot& snapshot : snapshots) {
      if (snapshot.generator == generator) {
        return true;
      }
    }
    return false;
  }
  CVector3f PortWorldFromLocal(const CVector3f& local) const {
    return PortWorldFromLocal(xe8_globalTranslation, x10c_globalScaleTransform, local);
  }
  static CVector3f PortWorldFromLocal(const CVector3f& globalTranslation,
                                      const CTransform4f& globalScaleTransform,
                                      const CVector3f& local) {
    const CVector3f transformed(
        globalScaleTransform.Get00() * local.GetX() + globalScaleTransform.Get01() * local.GetY() +
            globalScaleTransform.Get02() * local.GetZ() + globalScaleTransform.Get03(),
        globalScaleTransform.Get10() * local.GetX() + globalScaleTransform.Get11() * local.GetY() +
            globalScaleTransform.Get12() * local.GetZ() + globalScaleTransform.Get13(),
        globalScaleTransform.Get20() * local.GetX() + globalScaleTransform.Get21() * local.GetY() +
            globalScaleTransform.Get22() * local.GetZ() + globalScaleTransform.Get23());
    return CVector3f(globalTranslation.GetX() + transformed.GetX(),
                     globalTranslation.GetY() + transformed.GetY(),
                     globalTranslation.GetZ() + transformed.GetZ());
  }
  static void PortSetNestedHdrCarrier(CLight& light, const float sourceRgba[4], float intensity,
                                      float innerRadius, float outerRadius,
                                      u8 falloff = CLight::kPHF_Smooth) {
    const float linearColor[3] = {sourceRgba[0] * intensity, sourceRgba[1] * intensity,
                                  sourceRgba[2] * intensity};
    const CVector3f noOffset = CVector3f::Zero();
    light.SetPosition(noOffset);
    const float half = outerRadius > 0.f ? 0.5f * outerRadius : 1.f;
    light.SetAttenuation(1.f, 0.f, 1.f / (half * half));
    light.SetAngleAttenuation(intensity, 0.f, 0.f);
    light.SetPortHdr(linearColor, noOffset, innerRadius, outerRadius,
                      static_cast< CLight::EPortHdrFalloff >(falloff & 3));
    light.SetPortHdrBoundsRadius(outerRadius);
  }
  CVector3f PortSystemOrigin() const { return PortWorldFromLocal(xdc_translation); }
  CVector3f PortExternalTranslation() const {
    return xe8_globalTranslation + (xPortIntFrame ? xPortExtTranslation : xdc_translation);
  }
  CQuaternion PortExternalRotation() const {
    return xPortIntFrame ? CQuaternion::FromMatrix(xPortExtGlobalOrientation * xPortExtOrientation)
                         : PortSystemRotation();
  }
  CVector3f PortSystemTranslation() const { return xe8_globalTranslation + xdc_translation; }
  CQuaternion PortSystemRotation() const {
    return CQuaternion::FromMatrix(x22c_globalOrientation * x1d8_orientation);
  }
  CQuaternion PortSystemRotationVar() const {
    if (xPortEmvr.kssm != nullptr) {
      return xPortEmvr.hasRot ? xPortEmvr.rotQuat : CQuaternion::NoRotation();
    }
    return PortSystemRotation();
  }
  CVector3f PortExternalScale() const {
    return CVector3f(xPortExternalScale.GetX() * x16c_localScale.GetX(),
                     xPortExternalScale.GetY() * x16c_localScale.GetY(),
                     xPortExternalScale.GetZ() * x16c_localScale.GetZ());
  }
  void PortGlobalFrame(CVector3f& t, CQuaternion& q, CVector3f& s) const;
  void PortNestedLightFrame(CVector3f& pos, CVector3f& axis) const;
  bool PortIsRemastered() const;
  void PortCreateParticlesAtPositions(int n, const CVector3f* pos);
  const CGenDescription* PortDesc() const { return x28_loadedGenDesc; }
  CAssetId PortDescId() const { return x1c_genDesc.GetTag().GetId(); }
  int PortCurFrame() const { return x74_curFrame; }
  void PortCreateParticlesAtPositionsIncludingChildren(int n, const CVector3f* pos);
  u16 PortGetRealHandle(const PortGuid& g) const { return xPortVars.Find(g, EPortVarType::Real); }
  u16 PortGetIntHandle(const PortGuid& g) const { return xPortVars.Find(g, EPortVarType::Int); }
  u16 PortGetColorHandle(const PortGuid& g) const { return xPortVars.Find(g, EPortVarType::Color); }
  u16 PortGetVectorHandle(const PortGuid& g) const {
    return xPortVars.Find(g, EPortVarType::Vector);
  }
  void PortBindReal(u16 h, float v) { xPortVars.BindReal(h, v); }
  void PortBindInt(u16 h, int v) { xPortVars.BindInt(h, v); }
  void PortBindColor(u16 h, const CColor& v) { xPortVars.BindColor(h, v); }
  void PortBindVector(u16 h, const CVector3f& v) { xPortVars.BindVector(h, v); }
  void PortBindReal(const PortGuid& g, float v) { xPortVars.BindReal(PortGetRealHandle(g), v); }
  void PortBindInt(const PortGuid& g, int v) { xPortVars.BindInt(PortGetIntHandle(g), v); }
  void PortBindColor(const PortGuid& g, const CColor& v) {
    xPortVars.BindColor(PortGetColorHandle(g), v);
  }
  void PortBindVector(const PortGuid& g, const CVector3f& v) {
    xPortVars.BindVector(PortGetVectorHandle(g), v);
  }
  void PortBindExternal(const SPortExternalVar& v) { xPortVars.BindExternal(v); }
  const CPortVarMemory& PortVars() const { return xPortVars; }
  void PortGlobalIsPresented();
  void PortSetHudScene(float eyeScale);
  static void PortSetHudMeshUpright(bool on);
  void PortCollectNestedLightSnapshots(std::vector< CPortNestedLightSnapshot >& out) const {
    PortCollectNestedLightSnapshots(out, false);
  }
  void PortCollectNestedLightSnapshots(std::vector< CPortNestedLightSnapshot >& out,
                                       bool includeSelf) const;
#endif

private:
  TLockedToken< CGenDescription > x1c_genDesc;
  CGenDescription* x28_loadedGenDesc;
  EModelOrientationType x2c_orientType;
  bool PortParentMatrices() const {
#ifdef TARGET_PC
    return x2c_orientType == kMOT_One || x28_loadedGenDesc->xPortBirthOrientation;
#else
    return x2c_orientType == kMOT_One;
#endif
  }
  rstl::vector< CParticle > x30_particles;
  rstl::vector< CVector3f > x40;
  rstl::vector< CMatrix3f > x50_parentMatrices;
  rstl::vector< CAdvancedValues > x60_advValues;
  int x70_internalStartFrame;
  int x74_curFrame;
  double x78_curSeconds;
  float x80_timeDeltaScale;
  int x84_prevFrame;
  bool x88_particleEmission;
  float x8c_generatorRemainder;
  int x90_MAXP;
  short x94_randomSeed;
  float x98_generatorRate;
  float x9c_externalVars[16];
#ifdef TARGET_PC
  bool xPortExternalSet = false;
#endif
  CVector3f xdc_translation;
  CVector3f xe8_globalTranslation;
  CVector3f xf4_POFS;
  CVector3f x100_globalScale;
  CTransform4f x10c_globalScaleTransform;
  CTransform4f x13c_globalScaleTransformInverse;
  CVector3f x16c_localScale;
  CTransform4f x178_localScaleTransform;
  CTransform4f x1a8_localScaleTransformInverse;
  CTransform4f x1d8_orientation;
  CMatrix3f x208_orientationInverse;
  CTransform4f x22c_globalOrientation;
  uint x25c_activeParticleCount;
  uint x260_cumulativeParticles;
  uint x264_recursiveParticleCount;
  int x268_PSLT;
  bool x26c_24_translationDirty : 1;
  bool x26c_25_LIT_ : 1;
  bool x26c_26_AAPH : 1;
  bool x26c_27_ZBUF : 1;
  bool x26c_28_zTest : 1;
  bool x26c_29_ORNT : 1;
  bool x26c_30_MBLR : 1;
  bool x26c_31_LINE : 1;
  bool x26d_24_FXLL : 1;
  bool x26d_25_warmedUp : 1;
  bool x26d_26_modelsUseLights : 1;
  bool x26d_27_enableOPTS : 1;
  bool x26d_28_enableADV : 1;
  int x270_MBSP;
  uchar x274_backupLightActive;
  union {
    struct {
      bool x278_hasVMD[4];
    };
    uint x278_vmdStates;
  };
  CRandom16 x27c_randState;
  CModVectorElement* x280_VELSources[4];
#ifdef TARGET_PC
  bool xPortVelFinalizes = false;
  bool xPortVelocityGlobal[4] = {};
  int xPortShutdownCountdown = -1;
  int xPortShutdownTotal = 0;
  float xPortVisibility = 1.f;
  uint32_t xPortVisibilityId = 0;
  int xPortVisibilityFrame = -1;
#endif
  rstl::vector< CParticleGen* > x290_activePartChildren;
  int x2a0_CSSD;
  int x2a4_SISY;
  int x2a8_PISY;
  int x2ac_SSSD;
  CVector3f x2b0_SSPO;
  int x2bc_SESD;
  CVector3f x2c0_SEPO;
  float x2cc;
  float x2d0;
  CVector3f x2d4_aabbMin;
  CVector3f x2e0_aabbMax;
  float x2ec_maxSize;
  CAABox x2f0_systemBounds;
  LightType x308_lightType;
  CColor x30c_LCLR;
  float x310_LINT;
  CVector3f x314_LOFF;
  CVector3f x320_LDIR;
  EFalloffType x32c_falloffType;
  float x330_LFOR;
  float x334_LSLA;
  CColor x338_moduColor;
#ifdef TARGET_PC
  CPortVarMemory xPortVars;
  uint xPortStepGeneration;
  uint xPortGlobalGeneration;
  CVector3f xPortPrevGlobalTranslation;
  bool xPortPresenting;
  bool PortBeginPresent(CVector3f& savedGlobal);
  CVector3f xPortSpawnTranslation;
  CVector3f xPortPrevSpawnTranslation;
  uint xPortSpawnGeneration;
  uint xPortPrevSpawnGeneration;
  rstl::vector< CVector3f > xPortNewbornSaved;
  bool PortSpawnOffset(CVector3f& offset) const;
  void PortShiftNewborns(const CVector3f& shift);
  void PortRestoreNewborns();
  CVector3f xPortLineEnd[2];
  CVector3f xPortLineShift[2];
  bool xPortLineShiftSet;
  void PortShiftNewbornsAlongLine();

public:
  void PortSetNewbornLineShift(const CVector3f& firstEnd, const CVector3f& lastEnd,
                               const CVector3f& firstShift, const CVector3f& lastShift);

private:
  float xPortVsmt[kPortVfxVsmtCount];
  uint xPortVsmtMask;
  float xPortNestedHdrColor[4];
  float xPortNestedHdrInnerRadius, xPortNestedHdrOuterRadius;
  bool xPortNestedHdrRadiiValid;
  bool xPortLightEvaluated;
  uint xPortSeed;
  static uint sPortChildSeed;
  static bool sPortChildSeedSet;
  uint PortChildSeed(u32 childGuidWord) const {
    return PortChildSeed(childGuidWord, x290_activePartChildren.size());
  }
  uint PortChildSeed(u32 childGuidWord, uint siblings) const;
  struct PortPspsChild {
    int particle;
    CParticleGen* sys;
  };
  std::vector< PortPspsChild > xPortPsps;
  int xPortPspsCap = 0;
  bool xPortPspsTrim = false;
  void PortPspsSpawn(int index, const CVector3f& pos);
  void PortPspsUpdate(double dt);
  void PortPspsTrim();
  void PortPspsRemoved(int removed, int countBefore);
  void PortSeedSwooshChild(TToken< CSwooshDescription > child) const;
  std::vector< int > xPortKssmPeriods;
  void PortSpawnChildSystems();
  void PortSpawnTables();
  void PortSpawnTableEntry(size_t table, int frame);
  void PortAddChild(CParticleGen* child);
  struct PortKssmChild {
    const CGenDescription::PortKssm* kssm = nullptr;
    CParticleGen* child = nullptr;
    u32 component = 0;
    int frame = 0;
    CVector3f remPos = CVector3f::Zero();
    CVector3f pos = CVector3f::Zero();
    CVector3f vel = CVector3f::Zero();
    CTransform4f rot = CTransform4f::Identity();
    CQuaternion rotQuat = CQuaternion::NoRotation();
    bool hasRot = false;
    std::vector< float > latches;
  };
  std::vector< PortKssmChild > xPortKssmChildren;
  PortKssmChild* PortFindKssmChild(const CParticleGen* child);
  float PortKssmReal(PortKssmChild& state, u32 node);
  CVector3f PortKssmVector(PortKssmChild& state, u32 node);
  CQuaternion PortKssmRotation(PortKssmChild& state, u32 node);
  void PortKssmEvaluate(PortKssmChild& state);
  void PortKssmPlace(const PortKssmChild& state);
  PortKssmChild xPortMover;
  bool xPortMoverInit = false;
  bool xPortAsleep = false;
  bool xPortKilled = false;
  bool xPortFrozen = false;
  float PortSleepDistanceSq() const;
  PortKssmChild xPortEmvr;
  void PortInitKssmMover(PortKssmChild& state, const CGenDescription::PortKssm* kssm);
  CTransform4f PortSpawnFrame() const;
public:
  std::vector< std::pair< const void*, PortParticleMath::IndexShuffler > > xPortShufflers;
  PortParticleMath::IndexShuffler& PortShuffler(const void* element) {
    for (auto& entry : xPortShufflers) {
      if (entry.first == element) {
        return entry.second;
      }
    }
    xPortShufflers.emplace_back(element, PortParticleMath::IndexShuffler());
    return xPortShufflers.back().second;
  }
  CVector3f xPortPemvPrev = CVector3f::Zero();
  CVector3f xPortPemvDelta = CVector3f::Zero();
  bool xPortPemvStarted = false;
  void PortStepPemv();
  const CVector3f& PortEmitterVelocity() const { return xPortPemvDelta; }
  bool PortNoZTest() const { return x28_loadedGenDesc->xPortNoZTest; }
  u8 PortWaterSort() const { return x28_loadedGenDesc->xPortWaterSort; }
  float PortSortBias() const { return x28_loadedGenDesc->xPortSortBias; }

private:
  bool PortHasMover() const;
  void PortInitMover();
  void PortEvalSys(bool init);
  void PortStepMover();
  CVector3f PortSystemScale();
  void PortSetSystemScale(const CVector3f& scale);
  CVector3f PortChildScale() const;
  CVector3f xPortExternalScale{1.f, 1.f, 1.f};
  void PortApplyIntFrame(bool force);
  bool xPortIntFrame = false;
  CVector3f xPortSpawnSpread{1.f, 1.f, 1.f};
  float xPortHudEyeScale = 0.f;
  CVector3f PortSpreadSpawn(const CVector3f& rel) const;
  CTransform4f xPortExtOrientation = CTransform4f::Identity();
  CTransform4f xPortExtGlobalOrientation = CTransform4f::Identity();
  CVector3f xPortExtTranslation{0.f, 0.f, 0.f};
  CVector3f xPortIntEuler{0.f, 0.f, 0.f};
  CVector3f xPortIntTranslation{0.f, 0.f, 0.f};
  void PortApplySystemFrame();
  CVector3f xPortSysTranslation{0.f, 0.f, 0.f};
  CVector3f xPortTemTranslation{0.f, 0.f, 0.f};
  void PortVfxUpdateSystem();
  bool PortFollowsEmitter() const;
  bool PortFrameInWorld() const;
  bool PortUnitScale() const {
    return x28_loadedGenDesc->xPortXfmd == kPortXfmdFollowUnscaled ||
           x28_loadedGenDesc->xPortXfmd == kPortXfmdSystem;
  }
  CTransform4f PortEmitterFrame() const;
  void PortFollowEmitter(const CTransform4f& before);
  void PortRenderParticlesVfx();
  void PortRenderPlanarVfx(const CParticle& particle, int frame);
  void PortRenderMeshesVfx(CPortVfxMeshBatch& batch);
#endif

  static double kTickTime;
  static ushort sSeed;
  static int mParticleAliveCount;
  static int mParticleSystemAliveCount;
  static bool sSubtractBlend;
  static bool sMoveRedToAlphaBuffer;
};
CHECK_SIZEOF(CElementGen, 0x340)

#pragma cpp_extensions reset

#endif

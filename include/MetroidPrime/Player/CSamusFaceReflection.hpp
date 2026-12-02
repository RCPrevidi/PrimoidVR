#ifndef _CSAMUSFACEREFLECTION
#define _CSAMUSFACEREFLECTION

#include "MetroidPrime/CModelData.hpp"

#include "Kyoto/Math/CQuaternion.hpp"
#include "Kyoto/Math/CVector3f.hpp"

#include "rstl/single_ptr.hpp"

class CStateManager;
class CRandom16;
class CActorLights;

class CSamusFaceReflection {

public:
  explicit CSamusFaceReflection(const CStateManager& mgr);
  void PreDraw(const CStateManager& mgr);
  void Draw(const CStateManager& mgr) const;
  void Update(float dt, const CStateManager& mgr, CRandom16& rand);
#ifdef TARGET_PC
  void PortDrawInHelmet(const CStateManager& mgr, const CTransform4f& place, const CTransform4f& shape,
                        bool test) const;
#endif

private:
  CModelData x0_modelData;
  rstl::single_ptr< CActorLights > x4c_lights;
  CQuaternion x50_lookRot;
  CVector3f x60_lookDir;
  int x6c_;
  bool x70_hidden;
#ifdef TARGET_PC
  CColor xPortColor = CColor::Black();
  bool xPortHidden = true;
  CVector3f xPortFaceUp = CVector3f::Forward();
#endif
};

#endif

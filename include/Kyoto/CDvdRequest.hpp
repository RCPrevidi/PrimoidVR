#ifndef _CDVDREQUEST
#define _CDVDREQUEST

#include "dolphin/dvd.h"
#include "types.h"

class CDvdRequest {
public:
  virtual ~CDvdRequest() = 0;
  virtual void WaitUntilComplete() = 0;
  virtual bool IsComplete() = 0;
  virtual void PostCancelRequest() = 0;
  virtual int GetMediaType() const = 0;
#ifdef TARGET_PC
  virtual int PortTransferred() { return -1; }
  virtual bool PortCancelled() { return false; }
  virtual void PortPrioritize() {}
#endif
};

inline CDvdRequest::~CDvdRequest() {}

class CRealDvdRequest : public CDvdRequest {
public:
  CRealDvdRequest() : mFileInfo() {}
  ~CRealDvdRequest();
  void WaitUntilComplete();
  bool IsComplete();
  void PostCancelRequest();
  int GetMediaType() const;
#ifdef TARGET_PC
  int PortTransferred();
  bool PortCancelled();
  void PortPrioritize();
#endif

  DVDFileInfo* FileInfo() { return &mFileInfo; }

private:
  DVDFileInfo mFileInfo;
};

class CARAMDvdRequest : public CDvdRequest {
public:
  CARAMDvdRequest(uint i) : x4_dmaReq(i) {}
  void WaitUntilComplete();
  bool IsComplete();
  void PostCancelRequest();
  int GetMediaType() const;

private:
  uint x4_dmaReq;
};

#endif

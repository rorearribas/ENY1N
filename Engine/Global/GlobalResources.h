#pragma once
#include "Engine/Managers/MemoryTracker.h"
#include "Libs/Parallelization/ThreadPool.h"
#include "Libs/Utils/Delegate.h"

#include <d3d11.h>
#include <d3d11_1.h>
#include <wrl/client.h>

namespace global
{
  // Win handle
  namespace window
  {
    extern HWND Hwnd;
  }

  namespace mem
  {
    extern CMemoryTracker MemoryTracker;
  }

  // Global threading
  namespace threading
  {
    extern async::CThreadPool ThreadPool;
  }

  // DirectX
  namespace api
  {
    //// Device
    //extern ID3D11Device* Device;
    //extern ID3D11DeviceContext* DeviceContext;

    // Release memory
    template<typename _ID3D11Resource>
    inline bool SafeRelease(_ID3D11Resource*& _pPtr)
    {
      if (_pPtr)
      {
        _pPtr->Release();
        _pPtr = nullptr;
      }
      return !_pPtr;
    }
  }

  // Release objects
  template<typename T>
  inline bool ReleaseObject(T*& _pPtr)
  {
    if (_pPtr)
    {
      delete _pPtr;
      _pPtr = nullptr;
    }
    return !_pPtr;
  }

  // Global delegates
  namespace delegates
  {
    extern std::vector<utils::CDelegate<void(uint32_t, uint32_t)>> OnWindowResizeDelegatesList;
    extern utils::CDelegate<void(RAWKEYBOARD*)> OnUpdateKeyboardDelegate;
    extern utils::CDelegate<void(RAWMOUSE*)> UpdateMouseDelegate;
  }
}



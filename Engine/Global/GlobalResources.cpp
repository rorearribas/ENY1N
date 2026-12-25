#include "GlobalResources.h"
#include "Engine/Render/Graphics/Mesh.h"

namespace global
{
  // Win handle
  namespace window
  {
    HWND Hwnd = nullptr;
  }

  // Memory tracker
  namespace mem
  {
    CMemoryTracker MemoryTracker;
  }

  // Global threading
  namespace threading
  {
    async::CThreadPool ThreadPool;
  }

  // DirectX
  namespace api
  {
   // Device
   //ID3D11Device* Device;
   //ID3D11DeviceContext* DeviceContext;
  }

  // Global delegates
  namespace delegates
  {
    std::vector<utils::CDelegate<void(uint32_t, uint32_t)>> OnWindowResizeDelegatesList;
    utils::CDelegate<void(RAWKEYBOARD*)> OnUpdateKeyboardDelegate;
    utils::CDelegate<void(RAWMOUSE*)> UpdateMouseDelegate;
  }
}

void* operator new(std::size_t size)
{
  void* ptr = malloc(size);
  if (!ptr)
  {
    throw std::bad_alloc();
  }
  global::mem::MemoryTracker.RegisterMem(size);
  return ptr;
}
void operator delete(void* ptr, size_t size) noexcept
{
  global::mem::MemoryTracker.DeregisterMem(size);
  free(ptr);
}
void* operator new[](std::size_t size)
{
  void* ptr = malloc(size);
  if (!ptr)
  {
    throw std::bad_alloc();
  }
  global::mem::MemoryTracker.RegisterMem(size);
  return ptr;
}
void operator delete[](void* ptr, size_t size) noexcept
{
  global::mem::MemoryTracker.DeregisterMem(size);
  free(ptr);
}

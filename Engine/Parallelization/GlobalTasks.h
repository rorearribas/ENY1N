#pragma once
#include <stdint.h>
#include "Libs/Parallelization/Task.h"
#include "Engine/Render/RenderTypes.h"

namespace render { class CCamera; }

namespace tasks
{
  // Primitive culling task structure
  template<typename ContainerType, uint16_t MAX_BLOCK>
  struct TPrimitivesCullingTask : public async::ITask
  {
    typedef std::array<bool, MAX_BLOCK> TDrawablePrimitives;

    const render::CCamera* pRenderCamera = nullptr;
    const ContainerType* pContainer = nullptr;

    uint16_t StartOffset = 0;
    uint16_t EndOffset = 0;

    virtual bool Execute() override
    {
      if (!pContainer)
      {
        return false;
      }

      uint16_t uIterator = 0u;
      for (uint16_t uI = StartOffset; uI < EndOffset; uI++)
      {
        // Get primitive
        const render::gfx::CPrimitive* pPrimitive = pContainer->GetRawValue(uI);
#ifdef _DEBUG
        assert(pPrimitive); // Sanity check
#endif
        if (!pPrimitive->IsVisible())
        {
          m_lstDrawablePrimitives[uIterator++] = false;
          continue;
        }

        // Set default value
        bool bIsOnFrustum = true;

        // Do culling
        if (pRenderCamera && pPrimitive->IsCullEnabled()) // Check culling
        {
          bIsOnFrustum = pRenderCamera->IsOnFrustum(pPrimitive->GetWorldAABB());
        }

        m_lstDrawablePrimitives[uIterator++] = bIsOnFrustum;
        m_bHasDrawableItems = bIsOnFrustum || m_bHasDrawableItems;
      }

      return true;
    }

    // Get result
    inline const TDrawablePrimitives& GetCachedValues(bool& _bHasDrawableItems) const
    {
      _bHasDrawableItems = m_bHasDrawableItems;
      return m_lstDrawablePrimitives;
    }

  private:
    TDrawablePrimitives m_lstDrawablePrimitives = TDrawablePrimitives();
    bool m_bHasDrawableItems = false;
  };

  // Model culling task structure
  template<typename ContainerType, uint16_t MAX_BLOCK>
  struct TModelCullingTask : public async::ITask
  {
    typedef std::array<scene::TCachedModel, MAX_BLOCK> TCachedModels;

    const render::CCamera* pRenderCamera = nullptr;
    const ContainerType* pContainer = nullptr;

    uint16_t StartOffset = 0;
    uint16_t EndOffset = 0;

    virtual bool Execute() override
    {
      if (!pContainer)
      {
        return false;
      }

      uint16_t uIterator = 0u;
      for (uint16_t uI = StartOffset; uI < EndOffset; uI++)
      {
        // Get primitive
        const render::gfx::CModel* pModel = pContainer->GetRawValue(uI);
#ifdef _DEBUG
        assert(pModel); // Sanity check
#endif
        // Handle model
        scene::TCachedModel& rCachedModel = m_lstCachedModels[uIterator++];
        rCachedModel.Visible = pModel->IsVisible();

        // Check culling
        bool bDoModelCulling = rCachedModel.Visible && pModel->IsCullEnabled();
        if (pRenderCamera && bDoModelCulling)
        {
          rCachedModel.Visible = pRenderCamera->IsOnFrustum(pModel->GetWorldAABB());
        }

        // Handle instances
        rCachedModel.InstanceCount = 0;
        const render::gfx::TInstances& lstInstances = pModel->GetInstances();
        for (uint32_t uJ = 0; uJ < lstInstances.GetSize(); uJ++)
        {
          utils::CWeakPtr<render::gfx::CRenderInstance> pInstance = lstInstances[uJ];
          if (!pInstance->IsVisible())
          {
            continue;
          }
          bool bOnFrustum = true;
          if (pRenderCamera && pInstance->IsCullEnabled()) // Check culling
          {
            bOnFrustum = pRenderCamera->IsOnFrustum(pInstance->GetWorldAABB());
          }
          if (bOnFrustum)
          {
            rCachedModel.DrawableInstances[rCachedModel.InstanceCount++] = pInstance->GetInstanceID();
          }
        }

        // Register drawable model
        if (rCachedModel.Visible || rCachedModel.InstanceCount > 0)
        {
          rCachedModel.Index = uI;
          m_bHasDrawableItems = true;
        }
      }

      return true;
    }

    // Get result
    inline const TCachedModels& GetCachedValues(bool& _bHasDrawableItems) const
    {
      _bHasDrawableItems = m_bHasDrawableItems;
      return m_lstCachedModels;
    }

  private:
    TCachedModels m_lstCachedModels = TCachedModels();
    bool m_bHasDrawableItems = false;
  };
}


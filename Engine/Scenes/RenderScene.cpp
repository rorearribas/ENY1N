#include "RenderScene.h"
#include "Engine/Camera/Camera.h"
#include "Engine/Render/Graphics/Primitive.h"
#include "Engine/Render/Utils/PrimitiveUtils.h"
#include "Engine/Render/Lighting/Light.h"
#include "Engine/Render/Lighting/DirectionalLight.h"
#include "Engine/Managers/ResourceManager.h"
#include "Engine/Global/GlobalResources.h"

#include "Libs/Parallelization/ThreadPool.h"
#include "Libs/Parallelization/Task.h"

#include "Libs/Macros/GlobalMacros.h"
#include <cassert>

namespace scene
{
  // Testing
  static async::CThreadPool oThreadPool;

  struct TFrustumCullingTask : public async::ITask
  {
    const render::CCamera* pRenderCamera = nullptr;
    collision::CAABB WorldAABB = collision::CAABB();

    uint16_t ObjectID = 0u;
    bool DoCulling = false;
    bool IsVisible = false;

    virtual bool Execute() override
    {
      if (!IsVisible)
      {
        m_bIsOnFrustum = false;
        return false;
      }

      // Set default value
      m_bIsOnFrustum = true;

      // Do culling
      if (DoCulling && pRenderCamera) // Check culling
      {
        m_bIsOnFrustum = pRenderCamera->IsOnFrustum(WorldAABB);
      }

      return true;
    }

    // Get result
    inline bool IsOnFrustum() const { return m_bIsOnFrustum; }

  private:
    bool m_bIsOnFrustum = false;
  };

  static constexpr uint16_t s_uMaxTask = 10000u;
  std::array<TFrustumCullingTask, s_uMaxTask> FrustumCullingTasks;

  template<typename _ContainerType,  uint16_t MAX_BLOCK>
  struct TPrimitivesCullingTask : public async::ITask
  {
    typedef std::array<bool, MAX_BLOCK> TDrawablePrimitives;

    const render::CCamera* pRenderCamera = nullptr;
    const _ContainerType* pContainer = nullptr;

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
        if (pPrimitive->IsCullEnabled() && pRenderCamera) // Check culling
        {
          bIsOnFrustum = pRenderCamera->IsOnFrustum(pPrimitive->GetWorldAABB());
        }

        m_lstDrawablePrimitives[uIterator++] = bIsOnFrustum;
        m_bHasDrawableItems = bIsOnFrustum || m_bHasDrawableItems;
      }

      return true;
    }

    // Get result
    inline const TDrawablePrimitives& GetCachedValues(bool &_bHasDrawableItems) const
    { 
      _bHasDrawableItems = m_bHasDrawableItems;
      return m_lstDrawablePrimitives; 
    }

  private:
    TDrawablePrimitives m_lstDrawablePrimitives = TDrawablePrimitives();
    bool m_bHasDrawableItems = false;
  };

  static constexpr uint16_t s_uMaxBlock = 64u;
  static constexpr uint16_t s_uPrimitiveCullingTasks = s_uMaxPrimitives / s_uMaxBlock;

  std::array<TPrimitivesCullingTask<TPrimitives, s_uMaxBlock>, s_uPrimitiveCullingTasks> PrimitiveCullingTask;
  std::array<TPrimitivesCullingTask<TDebugPrimitives, s_uMaxBlock>, s_uPrimitiveCullingTasks> DebugPrimitiveCullingTask;

  template<typename _ContainerType, uint16_t MAX_BLOCK>
  struct TModelCullingTask : public async::ITask
  {
    const render::CCamera* pRenderCamera = nullptr;
    const _ContainerType* pContainer = nullptr;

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
        if (!pModel->IsVisible())
        {
          m_lstDrawablePrimitives[uIterator++] = false;
          continue;
        }

        // Set default value
        bool bIsOnFrustum = true;

        // Do culling
        if (pModel->IsCullEnabled() && pRenderCamera) // Check culling
        {
          bIsOnFrustum = pRenderCamera->IsOnFrustum(pModel->GetWorldAABB());
        }

        m_lstDrawablePrimitives[uIterator++] = bIsOnFrustum;
        m_bHasDrawableItems = bIsOnFrustum || m_bHasDrawableItems;
      }

      return true;
    }

    // Get result
    inline const TCachedModel& GetCachedValues(bool& _bHasDrawableItems) const
    {
      _bHasDrawableItems = m_bHasDrawableItems;
      return m_lstDrawablePrimitives;
    }

  private:
    TCachedModel m_oCachedModel = TCachedModel();
    bool m_bHasDrawableItems = false;
  };

  struct TModelCullingJob
  {
    TFrustumCullingTask ModelCullTask;
    std::array<TFrustumCullingTask, render::gfx::s_uMaxDrawableInstances> InstancesCullTasks;
  };

  std::array<TModelCullingJob, s_uMaxModels> ModelCullingJobs;

  // ------------------------------------
  CRenderScene::~CRenderScene()
  {
    Clear();
  }
  // ------------------------------------
  void CRenderScene::CacheModels(const render::CCamera& _rRenderCamera)
  {
    if (!oThreadPool.IsInitialized())
    {
      oThreadPool.Start();
    }

    for (uint16_t uI = 0; uI < m_lstModels.GetSize(); uI++)
    {
      // Get model
      utils::CWeakPtr<render::gfx::CModel> pModel = m_lstModels[uI];

      TModelCullingJob& rJob = ModelCullingJobs[uI];
      TFrustumCullingTask& rModelTask = rJob.ModelCullTask;
      {
        rModelTask.pRenderCamera = &_rRenderCamera;
        rModelTask.ObjectID      = uI;

        rModelTask.DoCulling     = pModel->IsCullEnabled();
        rModelTask.WorldAABB     = pModel->GetWorldAABB();
        rModelTask.IsVisible     = pModel->IsVisible();
      }

      // Add task to thread pool
      oThreadPool.AddTask(&rModelTask);

      // Handle instances
      const render::gfx::TInstances& lstInstances = pModel->GetInstances();
      for (uint16_t uJ = 0; uJ < lstInstances.GetSize(); uJ++)
      {
        // Get instance
        utils::CWeakPtr<render::gfx::CRenderInstance> pInstance = lstInstances[uJ];

        // Setup culling task
        TFrustumCullingTask& rInstanceTask = rJob.InstancesCullTasks[uJ];
        {
          rInstanceTask.pRenderCamera = &_rRenderCamera;
          rInstanceTask.ObjectID      = pInstance->GetInstanceID();

          rInstanceTask.DoCulling     = pInstance->IsCullEnabled();
          rInstanceTask.WorldAABB     = pInstance->GetWorldAABB();
          rInstanceTask.IsVisible     = pInstance->IsVisible();
        }

        // Add task to thread pool
        oThreadPool.AddTask(&rInstanceTask);
      }
    }

    // Wait for all tasks to finish
    oThreadPool.WaitForAllTasks();

    // Cache models and instances
    uint16_t uDrawableModels = 0;
    for (uint16_t uI = 0u; uI < m_lstModels.GetSize(); ++uI)
    {
      // Get model
      utils::CWeakPtr<render::gfx::CModel> pModel = m_lstModels[uI];

      // Update culling results
      TCachedModel& rCachedModel = m_lstCachedModels[uDrawableModels];
      const TModelCullingJob& rJob = ModelCullingJobs[uI];
      rCachedModel.Visible = rJob.ModelCullTask.IsOnFrustum();

      rCachedModel.InstanceCount = 0;
      const auto& rInstancesCullTasks = rJob.InstancesCullTasks;
      const render::gfx::TInstances& lstInstances = pModel->GetInstances();

      for (uint16_t uJ = 0u; uJ < lstInstances.GetSize(); ++uJ)
      {
        if (rInstancesCullTasks[uJ].IsOnFrustum())
        {
          utils::CWeakPtr<render::gfx::CRenderInstance> pInstance = lstInstances[uJ];
          rCachedModel.DrawableInstances[rCachedModel.InstanceCount++] = pInstance->GetInstanceID();
        }
      }

      // Update drawable model
      if (rCachedModel.Visible || rCachedModel.InstanceCount > 0)
      {
        rCachedModel.Index = uI;
        uDrawableModels++;
      }
    }

    // Update drawable models count
    m_uDrawableModels = uDrawableModels;
  }
  // ------------------------------------
  const TCachedModels& CRenderScene::GetCachedModels(uint16_t& _uDrawableCount_) const
  {
    _uDrawableCount_ = m_uDrawableModels;
    return m_lstCachedModels;
  }
  // ------------------------------------
  void CRenderScene::CachePrimitives(const render::CCamera& _rRenderCamera)
  {
    if (!oThreadPool.IsInitialized())
    {
      oThreadPool.Start();
    }

    // Reset value
    m_uDrawablePrimitives = 0;
    if (m_lstPrimitives.IsEmpty())
    {
      return;
    }

    uint16_t uCurrentSize = static_cast<uint16_t>(m_lstPrimitives.GetSize());
    uint16_t uTaskCount = (uCurrentSize > 0) ? ((uCurrentSize + s_uMaxBlock - 1u) / s_uMaxBlock) : 1u;

    for (uint16_t uI = 0; uI < uTaskCount; uI++)
    {
      // Setup task
      auto& rTask = PrimitiveCullingTask[uI];
      {
        rTask.pContainer = &m_lstPrimitives;
        rTask.pRenderCamera = &_rRenderCamera;
        rTask.StartOffset = uI * (uCurrentSize / uTaskCount);
        rTask.EndOffset = (uI + 1) * (uCurrentSize / uTaskCount);
      }

      // Add task to thread pools
      oThreadPool.AddTask(&rTask);
    }

    // Wait for all tasks to finish
    oThreadPool.WaitForAllTasks();

    for (uint16_t uI = 0; uI < uTaskCount; uI++)
    {
      // Get task
      auto& rTask = PrimitiveCullingTask[uI];

      bool bHasDrawableItems = false;
      auto lstCachedValues = rTask.GetCachedValues(bHasDrawableItems);
      if (!bHasDrawableItems)
      {
        continue;
      }

      // Add drawable primitives to the list
      uint16_t uIterator = 0;
      for (uint16_t uJ = rTask.StartOffset; uJ < rTask.EndOffset; uJ++)
      {
        if (lstCachedValues[uIterator])
        {
          m_lstCachedPrimitives[m_uDrawablePrimitives++] = uJ;
        }
        uIterator++;
      }
    }
  }
  // ------------------------------------
  const scene::TCachedPrimitives& CRenderScene::GetCachedPrimitives(uint16_t& _uDrawableCount_) const
  {
    _uDrawableCount_ = m_uDrawablePrimitives;
    return m_lstCachedPrimitives;
  }
  // ------------------------------------
  utils::CWeakPtr<render::gfx::CModel> const CRenderScene::LoadModel(const char* _sModelPath)
  {
    // Check preload model
    utils::CWeakPtr<render::gfx::CModel> wpModel = {};
    for (uint32_t uModel = 0; uModel < m_lstModels.GetSize(); uModel++)
    {
      utils::CWeakPtr<render::gfx::CModel> wpCurrentModel = m_lstModels[uModel];
      if (wpCurrentModel->AllowInstancing() && wpCurrentModel->GetAssetPath() == _sModelPath)
      {
        wpModel = wpCurrentModel;
        break;
      }
    }

    if (m_lstModels.GetSize() >= m_lstModels.GetMaxSize() && !wpModel.IsValid())
    {
      WARNING_LOG("You have reached maximum models in the current scene!");
      return utils::CWeakPtr<render::gfx::CModel>();
    }

    // Create instance
    if (wpModel.IsValid() && wpModel->AllowInstancing())
    {
      utils::CWeakPtr<render::gfx::CRenderInstance> wpInstance = wpModel->CreateInstance();
#ifdef _DEBUG
      assert(wpInstance.IsValid());
#endif // DEBUG
      LOG("Created Instance! -> " << _sModelPath);
    }
    else
    {
      // Load model
      CResourceManager* pResourceManager = CResourceManager::GetInstance();
      render::gfx::TModelData rModelData = pResourceManager->LoadModel(_sModelPath);

      // Vertex buffer
      CBufferHandler rVtxBufferHandler = CBufferHandler();
      uint32_t uVertexCount = static_cast<uint32_t>(rModelData.VertexData.size());
      render::gfx::TVertexData* pVertexData = rModelData.VertexData.data();
      if (!m_oModelsVB.Alloc(*m_pCommands, pVertexData, uVertexCount, rVtxBufferHandler))
      {
        return utils::CWeakPtr<render::gfx::CModel>();
      }

      // Index buffer
      for (uint32_t uIdx = 0; uIdx < rModelData.MeshesCount; uIdx++)
      {
        // Allocate
        CBufferHandler rIdxBufferHandler = CBufferHandler();
        uint32_t uIdxCount = static_cast<uint32_t>(rModelData.Indices[uIdx].size());
        uint32_t* pIndices = rModelData.Indices[uIdx].data();
        if (!m_oModelsIB.Alloc(*m_pCommands, pIndices, uIdxCount, rIdxBufferHandler))
        {
          return utils::CWeakPtr<render::gfx::CModel>();
        }
        // Set idx buffer handler
        render::gfx::CMesh& rMesh = rModelData.Meshes[uIdx];
        rMesh.SetIdxBufferHandler(rIdxBufferHandler);
      }

      // Create model
      wpModel = m_lstModels.Create(rModelData);
      wpModel->SetVtxBufferHandler(rVtxBufferHandler);
      SUCCESS_LOG("Created model! -> " << _sModelPath);
    }

    return wpModel;
  }
  // ------------------------------------
  bool CRenderScene::DestroyModel(utils::CWeakPtr<render::gfx::CModel> _wpModel_)
  {
    if (!_wpModel_.IsValid())
    {
      return false;
    }

    // Get info
    uint32_t uModelIdx = static_cast<uint32_t>(m_lstModels.FindIndex(_wpModel_));
    uint16_t uCurrentSize = static_cast<uint16_t>(m_lstModels.GetSize());

    const CBufferHandler& rVtxBufferHandler = _wpModel_->GetVtxBufferHandler();
    uint32_t uVtxDisplacement = 0;
    m_oModelsVB.Free(*m_pCommands, rVtxBufferHandler, uVtxDisplacement);

    if (uVtxDisplacement > 0)
    {
      uint32_t uFirstOffset = rVtxBufferHandler.BeginOffset;
      for (uint32_t uI = (uModelIdx + 1); uI < uCurrentSize; uI++)
      {
        utils::CWeakPtr<render::gfx::CModel> pModel = m_lstModels[uI];
        CBufferHandler rBufferHandler = pModel->GetVtxBufferHandler();

        uint32_t uOffsetSize = rBufferHandler.GetOffset();
        rBufferHandler.BeginOffset = uFirstOffset;
        rBufferHandler.EndOffset = rBufferHandler.BeginOffset + uOffsetSize;

        pModel->SetVtxBufferHandler(rBufferHandler);
        uFirstOffset = rBufferHandler.EndOffset;
      }
    }

    // Get meshes
    uint16_t uCount = 0;
    render::gfx::TMeshes& lstMeshes = _wpModel_->GetMeshes(uCount);

    uint32_t uIdxDisplacement = 0;
    size_t tIndex = (uCount - 1);
    render::gfx::TMeshes::reverse_iterator it = lstMeshes.rbegin();
    for (; it != lstMeshes.rend(); ++it, --tIndex)
    {
      const CBufferHandler& rBufferHandler = it->GetIdxBufferHandler();
      if (rBufferHandler.GetOffset() <= 0) continue;

      uint32_t uDisplacement = 0;
      m_oModelsIB.Free(*m_pCommands, rBufferHandler, uDisplacement);
      uIdxDisplacement += uDisplacement;
    }

    if (uIdxDisplacement > 0)
    {
      for (uint32_t uIdx = (uModelIdx + 1); uIdx < uCurrentSize; uIdx++)
      {
        uCount = 0;
        render::gfx::TMeshes& tmpMeshes = m_lstModels[uIdx]->GetMeshes(uCount);

        tIndex = (uCount - 1);
        it = tmpMeshes.rbegin();

        for (; it != tmpMeshes.rend(); ++it, --tIndex)
        {
          CBufferHandler rIdxBufferHandler = it->GetIdxBufferHandler();
          if (rIdxBufferHandler.GetOffset() <= 0) continue;

          // Apply displacement
          rIdxBufferHandler.BeginOffset -= uIdxDisplacement;
          rIdxBufferHandler.EndOffset -= uIdxDisplacement;
          it->SetIdxBufferHandler(rIdxBufferHandler);
        }
      }
    }

    return m_lstModels.RemoveAt(uModelIdx);
  }
  // ------------------------------------
  utils::CWeakPtr<render::gfx::CPrimitive> const CRenderScene::CreatePrimitive(render::EPrimitive _ePrimitiveType, render::ERenderMode _eRenderMode)
  {
    if (m_lstPrimitives.GetSize() >= m_lstPrimitives.GetMaxSize())
    {
      WARNING_LOG("You have reached maximum primitives in the current scene!");
      return utils::CWeakPtr<render::gfx::CPrimitive>();
    }

    // Create primitive data
    render::gfx::TPrimitiveData rPrimitiveData = render::gfx::CPrimitiveUtils::CreatePrimitive(_ePrimitiveType, _eRenderMode);

    // Vertex buffer
    CBufferHandler rVtxBufferHandler = CBufferHandler();
    uint32_t uVertexCount = static_cast<uint32_t>(rPrimitiveData.Vertices.size());
    if (!m_oPrimitivesVB.Alloc(*m_pCommands, rPrimitiveData.Vertices.data(), uVertexCount, rVtxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return utils::CWeakPtr<render::gfx::CPrimitive>();
    }

    // Index buffer
    CBufferHandler rIdxBufferHandler = CBufferHandler();
    uint32_t uIndices = static_cast<uint32_t>(rPrimitiveData.Indices.size());
    if (!m_oPrimitivesIB.Alloc(*m_pCommands, rPrimitiveData.Indices.data(), uIndices, rIdxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return utils::CWeakPtr<render::gfx::CPrimitive>();
    }

    // Create primitive
    utils::CWeakPtr<render::gfx::CPrimitive> pPrimitive = m_lstPrimitives.Create();
#ifdef _DEBUG
    assert(pPrimitive.IsValid()); // Sanity check
#endif

    // Calculate AABB
    collision::CAABB rAABB = collision::CAABB();
    collision::ComputeLocalAABB(rPrimitiveData.Vertices, rAABB);
    pPrimitive->SetLocalAABB(rAABB);

    // Type
    pPrimitive->SetRenderMode(_eRenderMode);
    pPrimitive->SetPrimitiveType(_ePrimitiveType);

    // Buffers
    pPrimitive->SetVtxBufferHandler(rVtxBufferHandler);
    pPrimitive->SetIdxBufferHandler(rIdxBufferHandler);

    return pPrimitive;
  }
  // ------------------------------------
  bool CRenderScene::DestroyPrimitive(utils::CWeakPtr<render::gfx::CPrimitive> _pPrimitive_)
  {
    return m_lstPrimitives.Remove(_pPrimitive_);
  }
  // ------------------------------------
  utils::CWeakPtr<render::lights::CDirectionalLight> const CRenderScene::CreateDirectionalLight()
  {
    return m_oLightManager.CreateDirectionalLight();
  }
  // ------------------------------------
  utils::CWeakPtr<render::lights::CPointLight> const CRenderScene::CreatePointLight()
  {
    return m_oLightManager.CreatePointLight();
  }
  // ------------------------------------
  utils::CWeakPtr<render::lights::CSpotLight> const CRenderScene::CreateSpotLight()
  {
    return m_oLightManager.CreateSpotLight();
  }
  // ------------------------------------
  bool CRenderScene::DestroyLight(utils::CWeakPtr<render::lights::CLight> _wpLight)
  {
    return m_oLightManager.DestroyLight(_wpLight);
  }
  // ------------------------------------
#ifdef _DEBUG
  void CRenderScene::CacheDebugPrimitives(const render::CCamera& _rRenderCamera)
  {
    if (!oThreadPool.IsInitialized())
    {
      oThreadPool.Start();
    }


    // Reset value
    m_uDrawableDebugPrimitives = 0;
    if (m_lstDebugPrimitives.IsEmpty())
    {
      return;
    }

    uint16_t uCurrentSize = static_cast<uint16_t>(m_lstDebugPrimitives.GetSize());
    uint16_t uTaskCount = (uCurrentSize > 0) ? ((uCurrentSize + s_uMaxBlock - 1u) / s_uMaxBlock) : 1u;

    for (uint16_t uI = 0; uI < uTaskCount; uI++)
    {
      // Setup task
      auto& rTask = DebugPrimitiveCullingTask[uI];
      {
        rTask.pContainer = &m_lstDebugPrimitives;
        rTask.pRenderCamera = &_rRenderCamera;
        rTask.StartOffset = uI * (uCurrentSize / uTaskCount);
        rTask.EndOffset = (uI + 1) * (uCurrentSize / uTaskCount);
      }

      // Add task to thread pools
      oThreadPool.AddTask(&rTask);
    }

    // Wait for all tasks to finish
    oThreadPool.WaitForAllTasks();

    for (uint16_t uI = 0; uI < uTaskCount; uI++)
    {
      // Get task
      auto& rTask = DebugPrimitiveCullingTask[uI];

      bool bHasDrawableItems = false;
      auto lstCachedValues = rTask.GetCachedValues(bHasDrawableItems);
      if (!bHasDrawableItems)
      {
        continue;
      }

      // Add drawable primitives to the list
      uint16_t uIterator = 0;
      for (uint16_t uJ = rTask.StartOffset; uJ < rTask.EndOffset; uJ++)
      {
        if (lstCachedValues[uIterator])
        {
          m_lstCachedDebugPrimitives[m_uDrawableDebugPrimitives++] = uJ;
        }
        uIterator++;
      }
    }
  }
  // ------------------------------------
  const scene::TCachedDebugPrimitives& CRenderScene::GetCachedDebugPrimitives(uint16_t& _uDrawableCount_) const
  {
    _uDrawableCount_ = m_uDrawableDebugPrimitives;
    return m_lstCachedDebugPrimitives;
  }
  // ------------------------------------
  void CRenderScene::DrawCapsule(const math::CVector3& _v3Pos, const math::CVector3& _v3Rot, const math::CVector3& _v3Color,
    float _fRadius, float _fHeight, int _iSubvH, int _iSubvV, render::ERenderMode _eRenderMode)
  {
    if (m_lstDebugPrimitives.GetSize() >= m_lstDebugPrimitives.GetMaxSize())
    {
      WARNING_LOG("You have reached maximum temporal items in the current scene");
      return;
    }

    // Create primitive data
    render::gfx::TPrimitiveData rPrimitiveData = render::gfx::CPrimitiveUtils::CreateCapsule(_fRadius, _fHeight, _iSubvH, _iSubvV, _eRenderMode);

    // Vertex buffer
    CBufferHandler rVtxBufferHandler = CBufferHandler();
    uint32_t uVertexCount = static_cast<uint32_t>(rPrimitiveData.Vertices.size());
    if (!m_oDebugPrimitivesVB.Alloc(*m_pCommands, rPrimitiveData.Vertices.data(), uVertexCount, rVtxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Index buffer
    CBufferHandler rIdxBufferHandler = CBufferHandler();
    uint32_t uIndices = static_cast<uint32_t>(rPrimitiveData.Indices.size());
    if (!m_oDebugPrimitivesIB.Alloc(*m_pCommands, rPrimitiveData.Indices.data(), uIndices, rIdxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Create temporal primitive
    render::gfx::CPrimitive* pPrimitive = m_lstDebugPrimitives.Alloc();
#ifdef _DEBUG
    assert(pPrimitive); // Sanity check
#endif

    // Calculate AABB
    collision::CAABB rAABB = collision::CAABB();
    collision::ComputeLocalAABB(rPrimitiveData.Vertices, rAABB);
    pPrimitive->SetLocalAABB(rAABB);

    // Setup
    math::CTransform rTransform = math::CTransform::CreateTransform(_v3Pos, _v3Rot, math::CVector3::One);
    pPrimitive->SetTransform(rTransform);
    pPrimitive->SetColor(_v3Color);

    // Type
    pPrimitive->SetPrimitiveType(render::EPrimitive::E3D_CAPSULE);
    pPrimitive->SetRenderMode(_eRenderMode);

    // Buffers
    pPrimitive->SetVtxBufferHandler(rVtxBufferHandler);
    pPrimitive->SetIdxBufferHandler(rIdxBufferHandler);
  }
  // ------------------------------------
  void CRenderScene::DrawCube(const math::CVector3& _v3Pos, const math::CVector3& _v3Rot, const math::CVector3& _v3Scl, const math::CVector3& _v3Color, render::ERenderMode _eRenderMode)
  {
    if (m_lstDebugPrimitives.GetSize() >= m_lstDebugPrimitives.GetMaxSize())
    {
      WARNING_LOG("You have reached maximum debug items in the current scene!");
      return;
    }

    // Create primitive data
    render::gfx::TPrimitiveData rPrimitiveData = render::gfx::CPrimitiveUtils::CreatePrimitive(render::EPrimitive::E3D_CUBE, _eRenderMode);

    // Vertex buffer
    CBufferHandler rVtxBufferHandler = CBufferHandler();
    uint32_t uVertexCount = static_cast<uint32_t>(rPrimitiveData.Vertices.size());
    if (!m_oDebugPrimitivesVB.Alloc(*m_pCommands, rPrimitiveData.Vertices.data(), uVertexCount, rVtxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Index buffer
    CBufferHandler rIdxBufferHandler = CBufferHandler();
    uint32_t uIndices = static_cast<uint32_t>(rPrimitiveData.Indices.size());
    if (!m_oDebugPrimitivesIB.Alloc(*m_pCommands, rPrimitiveData.Indices.data(), uIndices, rIdxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Create temporal primitive
    render::gfx::CPrimitive* pPrimitive = m_lstDebugPrimitives.Alloc();
#ifdef _DEBUG
    assert(pPrimitive); // Sanity check
#endif

    // Calculate AABB
    collision::CAABB rAABB = collision::CAABB();
    collision::ComputeLocalAABB(rPrimitiveData.Vertices, rAABB);
    pPrimitive->SetLocalAABB(rAABB);

    // Setup
    math::CTransform rTransform = math::CTransform::CreateTransform(_v3Pos, _v3Rot, _v3Scl);
    pPrimitive->SetTransform(rTransform);
    pPrimitive->SetColor(_v3Color);

    // Type
    pPrimitive->SetPrimitiveType(render::EPrimitive::E3D_CUBE);
    pPrimitive->SetRenderMode(_eRenderMode);

    // Buffers
    pPrimitive->SetVtxBufferHandler(rVtxBufferHandler);
    pPrimitive->SetIdxBufferHandler(rIdxBufferHandler);
  }
  // ------------------------------------
  void CRenderScene::DrawSphere(const math::CVector3& _v3Pos, float _fRadius, int _iSubvH, int _iSubvV, const math::CVector3& _v3Color, render::ERenderMode _eRenderMode)
  {
    if (m_lstDebugPrimitives.GetSize() >= m_lstDebugPrimitives.GetMaxSize())
    {
      WARNING_LOG("You have reached maximum debug items in the current scene!");
      return;
    }

    // Create primitive data
    render::gfx::TPrimitiveData rPrimitiveData = render::gfx::TPrimitiveData();
    render::gfx::CPrimitiveUtils::CreateSphere(_fRadius, _iSubvH, _iSubvV, rPrimitiveData.Vertices);

    // Fill indices
    rPrimitiveData.Indices = (_eRenderMode == render::ERenderMode::SOLID) ? 
    render::gfx::CPrimitiveUtils::GetSphereIndices(_iSubvH, _iSubvV) : 
    render::gfx::CPrimitiveUtils::GetWireframeSphereIndices(_iSubvH, _iSubvV);

    // Vertex buffer
    CBufferHandler rVtxBufferHandler = CBufferHandler();
    uint32_t uVertexCount = static_cast<uint32_t>(rPrimitiveData.Vertices.size());
    if (!m_oDebugPrimitivesVB.Alloc(*m_pCommands, rPrimitiveData.Vertices.data(), uVertexCount, rVtxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Index buffer
    CBufferHandler rIdxBufferHandler = CBufferHandler();
    uint32_t uIndices = static_cast<uint32_t>(rPrimitiveData.Indices.size());
    if (!m_oDebugPrimitivesIB.Alloc(*m_pCommands, rPrimitiveData.Indices.data(), uIndices, rIdxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Create temporal primitive
    render::gfx::CPrimitive* pPrimitive = m_lstDebugPrimitives.Alloc();
#ifdef _DEBUG
    assert(pPrimitive); // Sanity check
#endif

    // Set AABB
    collision::CAABB rAABB = collision::CAABB();
    collision::ComputeLocalAABB(rPrimitiveData.Vertices, rAABB);
    pPrimitive->SetLocalAABB(rAABB);

    // Set values
    math::CTransform rTransform = math::CTransform::CreateTransform(_v3Pos, math::CVector3::Zero, math::CVector3::One);
    pPrimitive->SetTransform(rTransform);
    pPrimitive->SetColor(_v3Color);

    // Setup
    pPrimitive->SetRenderMode(_eRenderMode);
    pPrimitive->SetPrimitiveType(render::EPrimitive::E3D_SPHERE);

    // Buffers
    pPrimitive->SetVtxBufferHandler(rVtxBufferHandler);
    pPrimitive->SetIdxBufferHandler(rIdxBufferHandler);
  }
  // ------------------------------------
  void CRenderScene::DrawPlane(const math::CPlane& _rPlane, const math::CVector3& _v3Scl, const math::CVector3& _v3Color, render::ERenderMode _eRenderMode)
  {
    if (m_lstDebugPrimitives.GetSize() >= m_lstDebugPrimitives.GetMaxSize())
    {
      WARNING_LOG("You have reached maximum debug items in the current scene!");
      return;
    }

    // Create primitive data
    render::gfx::TPrimitiveData rPrimitiveData = render::gfx::CPrimitiveUtils::CreatePlane(_rPlane, _eRenderMode);

    // Vertex buffer
    CBufferHandler rVtxBufferHandler = CBufferHandler();
    uint32_t uVertexCount = static_cast<uint32_t>(rPrimitiveData.Vertices.size());
    if (!m_oDebugPrimitivesVB.Alloc(*m_pCommands, rPrimitiveData.Vertices.data(), uVertexCount, rVtxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Index buffer
    CBufferHandler rIdxBufferHandler = CBufferHandler();
    uint32_t uIndices = static_cast<uint32_t>(rPrimitiveData.Indices.size());
    if (!m_oDebugPrimitivesIB.Alloc(*m_pCommands, rPrimitiveData.Indices.data(), uIndices, rIdxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Create temporal primitive
    render::gfx::CPrimitive* pPrimitive = m_lstDebugPrimitives.Alloc();
#ifdef _DEBUG
    assert(pPrimitive); // Sanity check
#endif

    // Calculate AABB
    collision::CAABB rAABB = collision::CAABB();
    collision::ComputeLocalAABB(rPrimitiveData.Vertices, rAABB);
    pPrimitive->SetLocalAABB(rAABB);

    // Set values
    math::CTransform rTransform = math::CTransform::CreateTransform(_rPlane.GetPos(), math::CVector3::Zero, _v3Scl);
    pPrimitive->SetTransform(rTransform);
    pPrimitive->SetColor(_v3Color);

    // Type
    pPrimitive->SetRenderMode(_eRenderMode);
    pPrimitive->SetPrimitiveType(render::EPrimitive::E3D_PLANE);

    // Buffers
    pPrimitive->SetVtxBufferHandler(rVtxBufferHandler);
    pPrimitive->SetIdxBufferHandler(rIdxBufferHandler);
  }
  // ------------------------------------
  void CRenderScene::DrawLine(const math::CVector3& _v3Start, const math::CVector3& _v3Dest, const math::CVector3& _v3Color)
  {
    if (m_lstDebugPrimitives.GetSize() >= m_lstDebugPrimitives.GetMaxSize())
    {
      WARNING_LOG("You have reached maximum debug items in the current scene!");
      return;
    }

    // Create primitive data
    render::gfx::TPrimitiveData rPrimitiveData = render::gfx::CPrimitiveUtils::CreateLine(_v3Start, _v3Dest);

    // Vertex buffer
    CBufferHandler rVtxBufferHandler = CBufferHandler();
    uint32_t uVertexCount = static_cast<uint32_t>(rPrimitiveData.Vertices.size());
    if (!m_oDebugPrimitivesVB.Alloc(*m_pCommands, rPrimitiveData.Vertices.data(), uVertexCount, rVtxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Index buffer
    CBufferHandler rIdxBufferHandler = CBufferHandler();
    uint32_t uIndices = static_cast<uint32_t>(rPrimitiveData.Indices.size());
    if (!m_oDebugPrimitivesIB.Alloc(*m_pCommands, rPrimitiveData.Indices.data(), uIndices, rIdxBufferHandler))
    {
      ERROR_LOG("Error allocating memory!");
      return;
    }

    // Create temporal item
    render::gfx::CPrimitive* pPrimitive = m_lstDebugPrimitives.Alloc();
#ifdef _DEBUG
    assert(pPrimitive); // Sanity check
#endif

    // Calculate AABB
    collision::CAABB rAABB = collision::CAABB();
    collision::ComputeLocalAABB(rPrimitiveData.Vertices, rAABB);
    pPrimitive->SetLocalAABB(rAABB);

    // Set values
    math::CTransform rTransform = math::CTransform::CreateTransform(math::CVector3::Zero, math::CVector3::Zero, math::CVector3::One);
    pPrimitive->SetTransform(rTransform);
    pPrimitive->SetColor(_v3Color);

    // Setup
    pPrimitive->SetRenderMode(render::ERenderMode::WIREFRAME);
    pPrimitive->SetPrimitiveType(render::EPrimitive::E3D_LINE);

    // Buffers
    pPrimitive->SetVtxBufferHandler(rVtxBufferHandler);
    pPrimitive->SetIdxBufferHandler(rIdxBufferHandler);
  }
  // ------------------------------------
  void CRenderScene::ClearDebugItems()
  {
    m_oDebugPrimitivesVB.ResetOffset();
    m_oDebugPrimitivesIB.ResetOffset();
    m_lstDebugPrimitives.Clear();
  }
  // ------------------------------------
  void CRenderScene::DrawOctree() const
  {
    m_pOctreeModels->DrawDebug();
    m_pOctreeInstances->DrawDebug();
  }
  // ------------------------------------
  void CRenderScene::RebuildOctree()
  {
    if (!m_pOctreeModels || !m_pOctreeInstances)
    {
      return;
    }

    // Rebuild octree
    std::vector<std::pair<render::gfx::CModel*, collision::CAABB>> lstModelObjects;
    std::vector<std::pair<render::gfx::CRenderInstance*, collision::CAABB>> lstInstanceObjects;

    for (uint32_t uI = 0; uI < m_lstModels.GetSize(); ++uI)
    {
      utils::CWeakPtr<render::gfx::CModel> pModel = m_lstModels[uI];
      lstModelObjects.emplace_back(pModel.GetPtr(), pModel->GetWorldAABB());

      const render::gfx::TInstances& lstInstances = pModel->GetInstances();
      for (uint32_t uJ = 0; uJ < lstInstances.GetSize(); ++uJ)
      {
        utils::CWeakPtr<render::gfx::CRenderInstance> pInstance = lstInstances[uJ];
        lstInstanceObjects.emplace_back(pInstance.GetPtr(), pInstance->GetWorldAABB());
      }
    }

    // Rebuild
    m_pOctreeModels->Rebuild(lstModelObjects);
    m_pOctreeInstances->Rebuild(lstInstanceObjects);
  }
#endif
  // ------------------------------------
  HRESULT CRenderScene::SetupBuffers()
  {
    // Create vertex buffer by models
    D3D11_BUFFER_DESC rVertexBufferDesc = D3D11_BUFFER_DESC();
    rVertexBufferDesc.ByteWidth = MAX_MODELS_VB_SIZE;
    rVertexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
    rVertexBufferDesc.BindFlags = D3D11_BIND_VERTEX_BUFFER;

    HRESULT hResult = m_oModelsVB.Init(*m_pRenderDevice, rVertexBufferDesc);
    if (FAILED(hResult))
    {
      ERROR_LOG("Error creating vertex buffer!");
      return hResult;
    }

    // Create index buffer by models
    D3D11_BUFFER_DESC rIndexBufferDesc = D3D11_BUFFER_DESC();
    rIndexBufferDesc.ByteWidth = MAX_MODELS_IB_SIZE;
    rIndexBufferDesc.Usage = D3D11_USAGE_DEFAULT;
    rIndexBufferDesc.BindFlags = D3D11_BIND_INDEX_BUFFER;

    hResult = m_oModelsIB.Init(*m_pRenderDevice, rIndexBufferDesc);
    if (FAILED(hResult))
    {
      ERROR_LOG("Error creating index buffer!");
      return hResult;
    }

    // Create vertex buffer by primitives
    rVertexBufferDesc.ByteWidth = MAX_PRIMITIVES_VB_SIZE;
    m_oPrimitivesVB.Init(*m_pRenderDevice, rVertexBufferDesc);
    if (FAILED(hResult))
    {
      ERROR_LOG("Error creating vertex buffer!");
      return hResult;
    }

    // Create index buffer by primitives
    rIndexBufferDesc.ByteWidth = MAX_PRIMITIVES_IB_SIZE;
    m_oPrimitivesIB.Init(*m_pRenderDevice, rIndexBufferDesc);
    if (FAILED(hResult))
    {
      ERROR_LOG("Error creating index buffer!");
      return hResult;
    }

#ifdef _DEBUG
    // Create vertex buffer by debug primitives
    rVertexBufferDesc.ByteWidth = MAX_DEBUG_PRIMITIVES_VB_SIZE;
    m_oDebugPrimitivesVB.Init(*m_pRenderDevice, rVertexBufferDesc);
    if (FAILED(hResult))
    {
      ERROR_LOG("Error creating vertex buffer!");
      return hResult;
    }

    // Create index buffer by debug primitives
    rIndexBufferDesc.ByteWidth = MAX_DEBUG_PRIMITIVES_IB_SIZE;
    m_oDebugPrimitivesIB.Init(*m_pRenderDevice, rIndexBufferDesc);
    if (FAILED(hResult))
    {
      ERROR_LOG("Error creating index buffer!");
      return hResult;
    }
#endif

#ifdef _DEBUG
    // Initialize Octree with world bounds - origin at (0,0,0) and size of 200x200x200
    math::CVector3 v3Min(100.0f, 100.0f, 100.0f), v3Max(-100.0f, -100.0f, -100.0f);
    collision::CAABB rWorldBounds(v3Min, v3Max);
    m_pOctreeModels = std::make_unique<COctree<render::gfx::CModel>>(rWorldBounds);
    m_pOctreeInstances = std::make_unique<COctree<render::gfx::CRenderInstance>>(rWorldBounds);
#endif

    return hResult;
  }
  // ------------------------------------
  void CRenderScene::Clear()
  {
    // Clear vertex buffers
    m_oModelsVB.Release();
    m_oPrimitivesVB.Release();
#ifdef _DEBUG
    m_oDebugPrimitivesVB.Release();
#endif

    // Clear index buffers
    m_oModelsIB.Release();
    m_oPrimitivesIB.Release();
#ifdef _DEBUG
    m_oDebugPrimitivesIB.Release();
#endif

    // Flush items
    m_lstModels.Clear();
    m_lstPrimitives.Clear();
#ifdef _DEBUG
    m_lstDebugPrimitives.Clear();
#endif
  }
}


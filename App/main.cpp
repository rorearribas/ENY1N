#include <iostream>
#include <random>

#include "Engine/Engine.h"
#include "Libs/Math/Vector2.h"
#include "Libs/Math/Vector3.h"
#include "Libs/Macros/GlobalMacros.h"

#include "Engine/Render/Graphics/Primitive.h"
#include "Engine/Render/Lighting/DirectionalLight.h"
#include "Engine/Scenes/SceneManager.h"

#include "Libs/Time/TimeManager.h"
#include "Libs/ImGui/imgui_internal.h"

#include "Engine/Render/Window/RenderWindow.h"
#include "Engine/Managers/ResourceManager.h"
#include "Engine/Managers/InputManager.h"
#include "Engine/Collisions/CollisionManager.h"
#include "Engine/Collisions/BoxCollider.h"
#include "Engine/Physics/PhysicsManager.h"
#include "Engine/Render/RenderTypes.h"
#include "Engine/Scenes/RenderScene.h"

#include "Game/GameManager/GameManager.h"
#include "Game/Entity/Components/ModelComponent/ModelComponent.h"
#include "Game/Entity/Components/LightComponent/LightComponent.h"
#include "Game/Entity/Components/CollisionComponent/CollisionComponent.h"
#include "Game/Entity/Components/RigidbodyComponent/RigidbodyComponent.h"

#include "Libs/ImGui/imgui.h"
#include "Libs/Math/Math.h"

#include "Reflection/TypeManager.h"
#include "Reflection/ReflectionMacros.h"
#include "Reflection/Base/TypeResolver.h"

#include "Libs/Parallelization/Task.h"
#include "Libs/Parallelization/ThreadPool.h"

static std::random_device rd;
std::mt19937 s_oGenerator(rd());

float GenerateFloat(float min, float max)
{
  std::uniform_real_distribution<float> dist(min, max);
  return dist(s_oGenerator);
}

const std::string& GenerateString(const std::vector<std::string>& lstStrings)
{
  if (lstStrings.empty())
  {
    static const std::string s_sEmpty = "";
    return s_sEmpty;
  }
  std::uniform_int_distribution<size_t> oDistribution(0, lstStrings.size() - 1);
  size_t uRandomIndex = oDistribution(s_oGenerator);
  return lstStrings[uRandomIndex];
}

static bool bThrowRay = false;

#define WIDTH 3840
#define HEIGHT 2160

int main()
{
  global::mem::s_oMemoryTracker.PrintStats();

  // Init
  engine::CEngine* pEngine = engine::CEngine::CreateSingleton();
  pEngine->Init(WIDTH, HEIGHT);

  scene::CSceneManager& rSceneManager = pEngine->GetSceneManager();
  if (render::CCamera* pRenderCamera = rSceneManager.GetRenderCamera())
  {
    pRenderCamera->SetPos(math::CVector3(0.0f, 10.0f, -10.0f));
    pRenderCamera->SetFov(45.0f);
  }

  global::mem::s_oMemoryTracker.PrintStats();

  // Time manager
  chrono::CTimeManager* pTimeManager = chrono::CTimeManager::CreateSingleton();
  pTimeManager->SetTargetFramerate(144);

  // Game manager
  game::CGameManager* pGameManager = game::CGameManager::CreateSingleton();
  // Collisions manager
  collision::CCollisionManager* pCollisionManager = collision::CCollisionManager::CreateSingleton();
  // Physics manager
  physics::CPhysicsManager* pPhysicsManager = physics::CPhysicsManager::CreateSingleton();
  // Input manager
  input::CInputManager* pInputManager = input::CInputManager::CreateSingleton();

  //Create directional light
  game::CEntity* pDirectionalLight = pGameManager->CreateEntity("Directional Light");
  game::CLightComponent* pDirComp = pDirectionalLight->RegisterComponent<game::CLightComponent>();
  pDirComp->CreateLight(render::ELight::DIRECTIONAL_LIGHT);

  float fOffsetZ = 0.0f;
 /* for (uint32_t uIndex = 0; uIndex < 3000u; uIndex++)
  {
    game::CEntity* pModelEnt = pGameManager->CreateEntity("Model");
    pModelEnt->SetPos(math::CVector3(GenerateFloat(-300.0f, 300.0f), GenerateFloat(10.0f, 60.0f), GenerateFloat(-400.0f, 400.0f)));
    game::CModelComponent* pModelTest = pModelEnt->RegisterComponent<game::CModelComponent>();
    pModelTest->LoadModel("models/spaceship/spaceship.fbx");
    fOffsetZ += 10;
  }

  for (uint32_t uIndex = 0; uIndex < 3000u; uIndex++)
  {
    game::CEntity* pModelEnt = pGameManager->CreateEntity("Model");
    pModelEnt->SetPos(math::CVector3(GenerateFloat(-300.0f, 300.0f), GenerateFloat(10.0f, 60.0f), GenerateFloat(-400.0f, 400.0f)));
    game::CModelComponent* pModelTest = pModelEnt->RegisterComponent<game::CModelComponent>();
    pModelTest->LoadModel("models/cube/cube.fbx");
    fOffsetZ += 10;
  }*/

  // Floor
  game::CEntity* pFloor = pGameManager->CreateEntity("Floor");
  pFloor->SetPos(math::CVector3(0.0f, 0.0f, 0.0f));
  game::CModelComponent* pFloorModelComp = pFloor->RegisterComponent<game::CModelComponent>();
  pFloorModelComp->LoadModel("models/floor/floor.fbx");
  pFloor->SetScl(math::CVector3(50.0f, 50.0f, 50.0f));
  game::CCollisionComponent* pCollComp = pFloor->RegisterComponent<game::CCollisionComponent>();
  pCollComp->CreateCollider(collision::EColliderType::BOX_COLLIDER);
  static_cast<collision::CBoxCollider*>(pCollComp->GetCollider())->SetSize(math::CVector3(100.0f, 0.0f, 100.0f));

  // Create primitives
  const uint32_t uSize = 3;
  render::EPrimitive ePrimitiveTypes[uSize] =
  {
    render::EPrimitive::E3D_CUBE,
    render::EPrimitive::E3D_SPHERE,
    render::EPrimitive::E3D_CAPSULE
  };
  collision::EColliderType eColliderTypes[uSize] =
  {
    collision::EColliderType::BOX_COLLIDER,
    collision::EColliderType::SPHERE_COLLIDER,
    collision::EColliderType::CAPSULE_COLLIDER
  };

  for (uint32_t uIndex = 0; uIndex < 50000; uIndex++)
  {
    game::CEntity* pPrimitiveTest = pGameManager->CreateEntity("Primitive");
    pPrimitiveTest->SetPos(math::CVector3(GenerateFloat(-1000.0f, 1000.0f), GenerateFloat(1000.0f, 1000.0f), GenerateFloat(-1000.0f, 1000.0f)));
    game::CModelComponent* pModelCompTest = pPrimitiveTest->RegisterComponent<game::CModelComponent>();
    pModelCompTest->CreatePrimitive(ePrimitiveTypes[(uint32_t)GenerateFloat(0, 3)], render::ERenderMode::SOLID);
    pModelCompTest->SetColor(math::CVector3(0.0f, 0.5f, 0.5f));

   /* game::CCollisionComponent* pCollTest = pPrimitiveTest->RegisterComponent<game::CCollisionComponent>();
    pCollTest->CreateCollider(eColliderTypes[uIndex]);

    game::CRigidbodyComponent* pRigidbodyComp = pPrimitiveTest->RegisterComponent<game::CRigidbodyComponent>();
    pRigidbodyComp->CreateRigidbody(physics::ERigidbodyType::KINEMATIC);*/
  }

  render::CCamera* const pCamera = pEngine->GetSceneManager().GetRenderCamera();
  render::CRender& rRender = pEngine->GetRender();
  rRender.ShowRenderWindow(true);

#ifdef _DEBUG
  // Only for testing purposes, in a real scenario, you would manage scenes differently
  if (scene::CRenderScene* pCurrentScene = rSceneManager.GetCurrentScene())
  {
    pCurrentScene->RebuildOctree();
  }
#endif // _DEBUG

  bool bDayNightCycle = false;
  const float fDayNightCycleSpeed = 50.0f;
  math::CVector3 v3DayNightCycle = math::CVector3(0.0f, 0.0f, 0.0f);

  float fFixedDeltaAcc = 0.0f;
  MSG oMsg = { 0 };

  //// TEST
  //async::CThreadPool oThreadPool;
  //oThreadPool.Start();
  // 
  //const uint32_t uMAX = 100;
  //static std::atomic<uint32_t> uCount = 0;

  //struct TPrintMessageTask : public async::ITask
  //{
  //  virtual bool Execute() override
  //  {
  //    for (uint32_t uIndex = 0; uIndex < 10000; uIndex++) { ++uCount; }
  //    std::cout << "Task executed in thread: " << std::this_thread::get_id() << " - Count:" << uCount << std::endl;
  //    return true;
  //  }
  //};

  //TPrintMessageTask oPrintMessageTask = TPrintMessageTask();
  //oThreadPool.AddTask(&oPrintMessageTask);
  //oPrintMessageTask.WaitTask();

  //for (uint32_t uIndex = 0; uIndex < uMAX; uIndex++)
  //{
  //  oThreadPool.AddTask(&oPrintMessageTask);
  //}

  //// Wait for all tasks to complete
  //oThreadPool.WaitForAllTasks();

  while (WM_QUIT != oMsg.message)
  {
    if (PeekMessage(&oMsg, nullptr, 0, 0, PM_REMOVE))
    {
      TranslateMessage(&oMsg);
      DispatchMessage(&oMsg);
    }
    else
    {
      // Prepare frame
      pEngine->PrepareFrame();

      // Calculate delta
      pTimeManager->BeginFrame();
      float fFixedDelta = pTimeManager->GetFixedDelta();
      float fOffset = math::Clamp(pTimeManager->GetDeltaTime(), 0.0f, pTimeManager->GetMaxFixedDelta());
      fFixedDeltaAcc += fOffset;

      // Update
      while (fFixedDeltaAcc >= fFixedDelta)
      {
        if (bDayNightCycle)
        {
          v3DayNightCycle.x += fDayNightCycleSpeed * fFixedDelta;
          math::CVector3 v3Dir = math::CMatrix4x4::CreateRotation(v3DayNightCycle) * math::CVector3::Forward;
          v3Dir.Normalize();
          pDirComp->SetDir(v3Dir);
        }

        pCamera->Update(fFixedDelta);
        pCamera->DrawDebug();

        pPhysicsManager->Update(fFixedDelta);
        pCollisionManager->Update(fFixedDelta);
        pGameManager->Update(fFixedDelta);

        pInputManager->Flush();
        fFixedDeltaAcc -= fFixedDelta;
      }

      ImGui::Begin("Testing");
      if (ImGui::Button("Enabled Raycast"))
      {
        bThrowRay = !bThrowRay;
      }
      if (ImGui::Button("Add models (1024 units)"))
      {
        for (uint32_t uIndex = 0; uIndex < 1024; uIndex++)
        {
          game::CEntity* pModelEnt = pGameManager->CreateEntity("Plant");
          pModelEnt->SetPos(math::CVector3(GenerateFloat(-100.0f, 100.0f), GenerateFloat(5.0f, 50.0f), GenerateFloat(-100.0f, 100.0f)));
          game::CModelComponent* pModelTest = pModelEnt->RegisterComponent<game::CModelComponent>();
          pModelTest->LoadModel("models/plant/Low-Poly Plant_.fbx");
          fOffsetZ += 10;
        }
      }
      if (ImGui::Button("Play/Pause - Day/Night Cycle"))
      {
        bDayNightCycle = !bDayNightCycle;
      }

      ImGui::End();

      ImGui::Begin("Creation test");
      if (ImGui::Button("Create Directional Light"))
      {
        // Create directional light
        game::CEntity* pTempLight = pGameManager->CreateEntity("Directional Light");
        game::CLightComponent* pTempComp = pTempLight->RegisterComponent<game::CLightComponent>();
        pTempComp->CreateLight(render::ELight::DIRECTIONAL_LIGHT);
      }
      if (ImGui::Button("Create Point light"))
      {
        // Create spot light
        game::CEntity* pTempLight = pGameManager->CreateEntity("Point Light");
        game::CLightComponent* pTempComp = pTempLight->RegisterComponent<game::CLightComponent>();
        pTempComp->CreateLight(render::ELight::POINT_LIGHT);
      }
      if (ImGui::Button("Create Spot light"))
      {
        // Create spot light
        game::CEntity* pTempLight = pGameManager->CreateEntity("Spot Light");
        game::CLightComponent* pTempComp = pTempLight->RegisterComponent<game::CLightComponent>();
        pTempComp->CreateLight(render::ELight::SPOT_LIGHT);
      }
      if (ImGui::Button("Create Model"))
      {
        game::CEntity* pModelEnt = pGameManager->CreateEntity("Plant");
        pModelEnt->SetPos(math::CVector3(GenerateFloat(-10.0f, 10.0f), GenerateFloat(5.0f, 50.0f), GenerateFloat(-10.0f, 10.0f)));
        game::CModelComponent* pModelTest = pModelEnt->RegisterComponent<game::CModelComponent>();
        pModelTest->LoadModel("models/plant/Low-Poly Plant_.fbx");
        fOffsetZ += 10;
      }
      ImGui::End();

      // Display framerate
      ImGuiWindowFlags iFlags =
        ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoFocusOnAppearing |
        ImGuiWindowFlags_NoNav;

      uint32_t uWidth = 0, uHeight = 0;
      const render::CRenderWindow& rRenderWindow = rRender.GetRenderWindow();
      rRenderWindow.GetWindowSize(uWidth, uHeight);

      ImGui::SetNextWindowPos(ImVec2(static_cast<float>(uWidth - 160.0f), 30.0f));
      if (ImGui::Begin("Watermark", nullptr, iFlags))
      {
        ImGui::Text("ENY1N | FPS: %.1f", ImGui::GetIO().Framerate);
      }
      ImGui::End();

      // Draw
      pEngine->Draw();

      // End frame
      pTimeManager->EndFrame();
    }
  }

  global::mem::s_oMemoryTracker.PrintStats();

  // Destroy
  pGameManager->DestroySingleton();
  pCollisionManager->DestroySingleton();
  pTimeManager->DestroySingleton();
  pInputManager->DestroySingleton();
  pEngine->DestroySingleton();

  global::mem::s_oMemoryTracker.PrintStats();
}
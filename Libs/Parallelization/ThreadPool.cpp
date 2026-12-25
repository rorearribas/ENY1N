#include "ThreadPool.h"
#include "Task.h"

#include <string>
#include <algorithm>

#if defined(_WIN32)
#include <windows.h>
#include <processthreadsapi.h>
#endif

namespace async
{
  namespace internal
  {
    static const uint32_t s_uDefaultThreads = 4u;
    static const std::string s_sPrefixWorkerID = "ThreadPool_Worker_";
  }
  // ------------------------------------
  void CThreadPool::Start(uint32_t _uThreadCount)
  {
    // Wait for any previous threads to finish
    Stop();

    // Set initial state
    m_eThreadPoolState.store(EThreadPoolState::E_INIT, std::memory_order_release);

    // Set max threads
    uint32_t uMaxThreads = std::thread::hardware_concurrency(); 
    uMaxThreads > 1 ? uMaxThreads-- : uMaxThreads = 1;
    uMaxThreads = (uMaxThreads == 0) ? internal::s_uDefaultThreads : min(_uThreadCount, uMaxThreads);

    // Create threads
    for (uint32_t uI = 0; uI < uMaxThreads; uI++)
    {
      std::thread oWorkerThread = std::thread(&CThreadPool::WorkerThread, this);
      std::string sThreadName = internal::s_sPrefixWorkerID + std::to_string(uI + 1);
#if defined(_WIN32)
      std::wstring wWorkerThread(sThreadName.begin(), sThreadName.end());
      SetThreadDescription(oWorkerThread.native_handle(), wWorkerThread.c_str());
#endif
      m_lstThreads.emplace_back(std::move(oWorkerThread));
    }

    // Update state
    m_eThreadPoolState.store(EThreadPoolState::E_RUNNING, std::memory_order_release);
  }
  // ------------------------------------
  void CThreadPool::Stop()
  {
    m_eThreadPoolState.store(EThreadPoolState::E_STOPPED, std::memory_order_release);
    m_oSemaphore.notify_all();

    for (std::thread& oThread : m_lstThreads)
    {
      if (oThread.joinable())
      {
        oThread.join();
      }
    }

    // Flush tasks
    m_lstThreads.clear();
  }
  // ------------------------------------
  void CThreadPool::AddTask(async::ITask* _pTask)
  {
    // Add the task to the queue
    {
      std::lock_guard<std::mutex> lock(m_oMutex);
      m_uActiveTaskCount.fetch_add(1u, std::memory_order_relaxed);
      m_lstTasks.emplace_back(_pTask);
    }

    // Notify one worker thread that a new task is available
    m_oSemaphore.notify_one();
  }
  // ------------------------------------
  void CThreadPool::WaitForAllTasks()
  {
    while (m_uActiveTaskCount.load(std::memory_order_acquire) > 0)
    {
      std::this_thread::yield();
    }
  }
  // ------------------------------------
  void CThreadPool::WorkerThread()
  {
    while (true)
    {
      async::ITask* pTask = nullptr;
      {
        std::unique_lock<std::mutex> unique_lock(m_oMutex);
        m_oSemaphore.wait(unique_lock, [this]() { return IsStopped() || !m_lstTasks.empty(); });

        // If the thread pool is stopped and there are no tasks left, exit the loop
        if (IsStopped() && m_lstTasks.empty())
        {
          break;
        }

        // Get the next task from the queue
        pTask = m_lstTasks.front();
        m_lstTasks.pop_front();
      }

      if (pTask)
      {
        // Update task status to running
        pTask->SetStatus(ITask::ETaskStatus::RUNNING);

        // Execute the task
        bool bSuccess = pTask->Execute();

        // Update task status based on execution result
        pTask->SetStatus(bSuccess ? ITask::ETaskStatus::COMPLETED : ITask::ETaskStatus::FAILED);
        m_uActiveTaskCount.fetch_sub(1u, std::memory_order_relaxed);
      }
    }
  }
}


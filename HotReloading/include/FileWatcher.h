// FileWatcher.h
#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <exception>
#include <map>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

#include "Logger.h"

// Polls a directory on a worker thread. The worker never logs directly:
// log sinks (the editor console) are not thread-safe, so messages are queued
// and the owner drains them from the main thread via DrainMessages().
class FileWatcher
{
public:
    using Message = std::pair<LogLevel, std::string>;

    ~FileWatcher()
    {
        Stop();
    }

    void Watch(const std::string& path, 
               std::function<void(std::string)> onChange)
    {
        Stop();
        watchPath    = path;
        callback     = onChange;
        running      = true;
        watchThread  = std::thread([this]() { Run(); });
    }

    void Stop()
    {
        running = false;
        if (watchThread.joinable())
            watchThread.join();
    }

    // Main thread only: returns and clears messages queued by the worker.
    std::vector<Message> DrainMessages()
    {
        std::lock_guard<std::mutex> lock(messagesMutex);
        std::vector<Message> drained;
        drained.swap(pendingMessages);
        return drained;
    }

private:
    void Report(LogLevel level, std::string message)
    {
        std::lock_guard<std::mutex> lock(messagesMutex);
        pendingMessages.emplace_back(level, std::move(message));
    }

    void Run()
    {
        std::map<std::string, 
                 std::filesystem::file_time_type> lastWriteTimes;

        while (running)
        {
            try
            {
                if (!std::filesystem::exists(watchPath))
                {
                    std::this_thread::sleep_for(std::chrono::milliseconds(500));
                    continue;
                }

                for (auto& entry : std::filesystem::recursive_directory_iterator(watchPath))
                {
                    if (entry.path().extension() != ".cpp" &&
                        entry.path().extension() != ".h")
                    {
                        continue;
                    }

                    auto lastWrite = entry.last_write_time();
                    auto path      = entry.path().string();

                    if (lastWriteTimes.count(path) &&
                        lastWriteTimes[path] != lastWrite)
                    {
                        Report(LogLevel::Info, "File changed: " + path);
                        callback(path);
                    }

                    lastWriteTimes[path] = lastWrite;
                }
            }
            catch (const std::exception &e)
            {
                Report(LogLevel::Warning, std::string("File watcher error: ") + e.what());
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    }

    std::string                          watchPath;
    std::function<void(std::string)>     callback;
    std::thread                          watchThread;
    std::atomic<bool>                    running = false;
    std::mutex                           messagesMutex;
    std::vector<Message>                 pendingMessages;
};
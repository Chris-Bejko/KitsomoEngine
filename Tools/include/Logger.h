// Logger.h
#pragma once
#include <string>
#include <sstream>
#include <iostream>
#include <fstream>
#include <chrono>
#include <ctime>
#include <cstdlib>
#include <functional>
#include <mutex>
#ifdef _WIN32
#include <windows.h>
#endif

enum class LogLevel
{
    Info,
    Warning,
    Error,
    Debug,
    // Engine internals (each step of opening a project, every component
    // registered or spawned, every asset loaded). Hidden unless
    // SetTraceEnabled(true) or the KITSOMO_TRACE environment variable is set,
    // so the console shows what matters. Debug stays visible: scripts use it.
    Trace
};

class Logger
{
public:
    static Logger &get();

    // Register a callback to receive log messages
    using LogCallback = std::function<void(LogLevel, const std::string&)>;
    void SetCallback(LogCallback callback)
    {
        this->callback = callback;
    }

    template<typename... Args>
    void Log(LogLevel level, Args&&... args)
    {
        std::ostringstream oss;
        (oss << ... << std::forward<Args>(args));
        Print(level, oss.str());
    }

    void SetTraceEnabled(bool value) { traceEnabled = value; }
    bool IsTraceEnabled() const { return traceEnabled; }

    void SetLogToFile(bool value, std::string filename = "log.txt")
    {
        logToFile = value;
        if (logToFile)
            fileStream.open(filename, std::ios::app);
    }

private:
    Logger() = default;
    bool logToFile = false;
    bool traceEnabled = TraceFromEnvironment();
    std::ofstream fileStream;
    LogCallback callback;
    std::recursive_mutex mutex;

    static bool TraceFromEnvironment()
    {
#ifdef _WIN32
        char *value = nullptr;
        size_t length = 0;
        const bool set = _dupenv_s(&value, &length, "KITSOMO_TRACE") == 0 && value != nullptr && value[0] != '\0' &&
                         value[0] != '0';
        free(value);
        return set;
#else
        const char *value = std::getenv("KITSOMO_TRACE");
        return value != nullptr && value[0] != '\0' && value[0] != '0';
#endif
    }

    std::string GetPrefix(LogLevel level)
    {
        switch (level)
        {
        case LogLevel::Info:    return "[INFO]    ";
        case LogLevel::Warning: return "[WARNING] ";
        case LogLevel::Error:   return "[ERROR]   ";
        case LogLevel::Debug:   return "[DEBUG]   ";
        case LogLevel::Trace:   return "[TRACE]   ";
        default:                return "[LOG]     ";
        }
    }

    std::string GetTimestamp()
    {
        auto now = std::chrono::system_clock::now();
        std::time_t t = std::chrono::system_clock::to_time_t(now);
        char buf[20];
        struct tm timeInfo;
#ifdef _WIN32
        localtime_s(&timeInfo, &t);
#else
        localtime_r(&t, &timeInfo);
#endif
        strftime(buf, sizeof(buf), "%H:%M:%S", &timeInfo);
        return std::string(buf);
    }

    void SetConsoleColor(LogLevel level)
    {
#ifdef _WIN32
        HANDLE hConsole = GetStdHandle(STD_OUTPUT_HANDLE);
        switch (level)
        {
        case LogLevel::Info:    SetConsoleTextAttribute(hConsole, 15); break;
        case LogLevel::Warning: SetConsoleTextAttribute(hConsole, 14); break;
        case LogLevel::Error:   SetConsoleTextAttribute(hConsole, 12); break;
        case LogLevel::Debug:   SetConsoleTextAttribute(hConsole, 11); break;
        case LogLevel::Trace:   SetConsoleTextAttribute(hConsole, 8); break;
        }
#endif
    }

    void ResetConsoleColor()
    {
#ifdef _WIN32
        SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), 15);
#endif
    }

    void Print(LogLevel level, const std::string& message)
    {
        if (level == LogLevel::Trace && !traceEnabled)
            return;
        std::string output = "[" + GetTimestamp() + "] " + GetPrefix(level) + message;
        // Serializes stdout/file writes. The callback (editor console) is still
        // not thread-safe to *read*, so other threads should queue messages for
        // the main thread instead of logging directly (see FileWatcher).
        std::lock_guard<std::recursive_mutex> lock(mutex);
        SetConsoleColor(level);
        std::cout << output << std::endl;
        ResetConsoleColor();
        if (logToFile && fileStream.is_open())
            fileStream << output << "\n";
        // Fire callback if registered
        if (callback)
            callback(level, output);
    }
};

#define LOG_INFO(...)    Logger::get().Log(LogLevel::Info,    __VA_ARGS__)
#define LOG_WARNING(...) Logger::get().Log(LogLevel::Warning, __VA_ARGS__)
#define LOG_ERROR(...)   Logger::get().Log(LogLevel::Error,   __VA_ARGS__)
#define LOG_DEBUG(...)   Logger::get().Log(LogLevel::Debug,   __VA_ARGS__)
// Engine internals; hidden by default (see LogLevel::Trace).
#define LOG_TRACE(...)   Logger::get().Log(LogLevel::Trace,   __VA_ARGS__)
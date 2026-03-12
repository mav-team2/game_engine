#pragma once

#include <iostream>
#include <string>
#include <chrono>
#include <iomanip>
#include <sstream>

enum class LogLevel { DEBUG, INFO, WARN, ERROR };

inline std::string currentTimestamp() {
    auto now  = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms   = std::chrono::duration_cast<std::chrono::milliseconds>(
                    now.time_since_epoch()) % 1000;

    std::ostringstream oss;
    std::tm buf{};
#ifdef _WIN32
    localtime_s(&buf, &time);
#else
    localtime_r(&time, &buf);
#endif
    oss << std::put_time(&buf, "%H:%M:%S")
        << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return oss.str();
}

inline void logMsg(const LogLevel level, const std::string& msg) {
    const char* tag = "";
    switch (level) {
        case LogLevel::DEBUG: tag = "DEBUG"; break;
        case LogLevel::INFO:  tag = "INFO "; break;
        case LogLevel::WARN:  tag = "WARN "; break;
        case LogLevel::ERROR: tag = "ERROR"; break;
    }
    std::cerr << "[" << currentTimestamp() << "] [" << tag << "] " << msg << "\n";
}

#define LOG_DEBUG(msg) logMsg(LogLevel::DEBUG, msg)
#define LOG_INFO(msg)  logMsg(LogLevel::INFO,  msg)
#define LOG_WARN(msg)  logMsg(LogLevel::WARN,  msg)
#define LOG_ERROR(msg) logMsg(LogLevel::ERROR, msg)

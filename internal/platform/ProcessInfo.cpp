#include "platform/ProcessInfo.hpp"
#include "util/Log.hpp"

#if defined(__APPLE__)
#include <mach/mach.h>
#include <sys/resource.h>
#elif defined(__linux__)
#include <sys/resource.h>
#include <unistd.h>
#include <fstream>
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

namespace Lens::Internal {

#if defined(__APPLE__) || defined(__linux__)
    namespace {

        double seconds(const timeval& time)
        {
            LENS_LOG_BEGIN(debug, "seconds", time);
            LENS_RETURN(debug, "seconds", static_cast<double>(time.tv_sec) + static_cast<double>(time.tv_usec) * 1e-6);
        }

    } // namespace

    double processCpuSeconds()
    {
        LENS_LOG_BEGIN(debug, "processCpuSeconds");
        rusage usage{};
        if (getrusage(RUSAGE_SELF, &usage) != 0) {
            { LENS_LOG_END(debug, "processCpuSeconds", 0.0); return 0.0; }
        }
        LENS_RETURN(debug, "processCpuSeconds", seconds(usage.ru_utime) + seconds(usage.ru_stime));
    }
#endif

#if defined(__APPLE__)

    uint64_t processMemoryBytes()
    {
        LENS_LOG_BEGIN(debug, "processMemoryBytes");
        mach_task_basic_info info{};
        mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
        if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) != KERN_SUCCESS) {
            { LENS_LOG_END(debug, "processMemoryBytes", 0); return 0; }
        }
        LENS_RETURN(debug, "processMemoryBytes", info.resident_size);
    }

#elif defined(__linux__)

    uint64_t processMemoryBytes()
    {
        std::ifstream statm("/proc/self/statm"); // size and resident, in pages
        uint64_t size = 0;
        uint64_t resident = 0;
        if (!(statm >> size >> resident)) {
            return 0;
        }
        return resident * static_cast<uint64_t>(sysconf(_SC_PAGESIZE));
    }

#elif defined(_WIN32)

    uint64_t processMemoryBytes()
    {
        PROCESS_MEMORY_COUNTERS counters{};
        if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) {
            return 0;
        }
        return counters.WorkingSetSize;
    }

    double processCpuSeconds()
    {
        FILETIME creation{}, exit{}, kernel{}, user{};
        if (!GetProcessTimes(GetCurrentProcess(), &creation, &exit, &kernel, &user)) {
            return 0.0;
        }
        const auto toSeconds = [](const FILETIME& time) {
            const uint64_t ticks = (static_cast<uint64_t>(time.dwHighDateTime) << 32) | time.dwLowDateTime; // 100 nanosecond units
            return static_cast<double>(ticks) * 1e-7;
        };
        return toSeconds(kernel) + toSeconds(user);
    }

#else

    uint64_t processMemoryBytes() { return 0; }
    double processCpuSeconds() { return 0.0; }

#endif

} // Lens::Internal

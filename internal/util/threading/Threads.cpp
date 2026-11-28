#include "util/threading/Threads.hpp"

#include <algorithm>
#include <thread>

#if defined(__APPLE__)
#include <sys/sysctl.h>
#endif

namespace Lens::Internal {

    int hardwareThreads()
    {
        return std::max(1, static_cast<int>(std::thread::hardware_concurrency()));
    }

    int defaultThreads()
    {
        const int available = hardwareThreads();
#if defined(__APPLE__)
        // The fast cores of a machine that has fast and slow ones (a machine with only one kind has no second level, and the call fails: then every thread counts).
        int fastCores = 0;
        size_t size = sizeof(fastCores);
        if (sysctlbyname("hw.perflevel0.physicalcpu", &fastCores, &size, nullptr, 0) == 0 && fastCores >= 1) return std::min(fastCores, available);
#endif
        return available;
    }

    int resolveThreads(int wanted)
    {
        if (wanted <= 0) return defaultThreads();
        return std::min(wanted, hardwareThreads());
    }

} // Lens::Internal

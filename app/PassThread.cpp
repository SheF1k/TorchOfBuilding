#include "PassThread.h"

#include "tob/Upgrades.h"

#ifdef _WIN32
#include <windows.h>
#endif

void beginPassThread() {
    tob::useOneThread();
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#endif
}

#ifndef __StarfishWindowsSystemProxy__
#define __StarfishWindowsSystemProxy__

#ifdef STARFISH_WINDOWS_SYSTEM_PROXY
#include <string>
#endif

namespace Starfish {

#ifdef STARFISH_WINDOWS_SYSTEM_PROXY
__declspec(dllexport) void enableWindowsSystemProxy();
bool windowsSystemProxyEnabled();
bool resolveWindowsSystemProxy(const std::string& url, std::string& proxy);
#else
__declspec(dllimport) void enableWindowsSystemProxy();
#endif

} // namespace Starfish

#endif

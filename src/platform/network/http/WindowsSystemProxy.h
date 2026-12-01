#ifndef __StarfishWindowsSystemProxy__
#define __StarfishWindowsSystemProxy__

#include <string>

namespace Starfish {

bool resolveWindowsSystemProxy(const std::string& url, std::string& proxy);

} // namespace Starfish

#endif

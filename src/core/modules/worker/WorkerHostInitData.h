/*
 * Copyright (c) 2024-present Samsung Electronics Co., Ltd
 *
 *  This library is free software; you can redistribute it and/or
 *  modify it under the terms of the GNU Lesser General Public
 *  License as published by the Free Software Foundation; either
 *  version 2.1 of the License, or (at your option) any later version.
 *
 *  This library is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 *  Lesser General Public License for more details.
 *
 *  You should have received a copy of the GNU Lesser General Public
 *  License along with this library; if not, write to the Free Software
 *  Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301
 *  USA
 */

#ifndef __StarfishWorkerHostInitData__
#define __StarfishWorkerHostInitData__

namespace Starfish {

struct WorkerHostInitData {
    std::string url;
    std::string baseURL;
    std::string locale;
    std::string timezoneID;
    std::string userAgent;
    // Blob-URL workers: the page's blob store is not reachable from the
    // worker thread, so the script source is captured on the page thread
    // at construction time and evaluated directly in the worker.
    std::string inlineMainScript;
    bool hasInlineMainScript = false;
    bool isSecureContext = false;
};

} // namespace Starfish

#endif

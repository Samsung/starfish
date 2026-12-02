#!/usr/bin/env python3
# Copyright (c) 2026-present Samsung Electronics Co., Ltd.
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""`wpt serve`, with its --inject-script wrapper fixed for untyped responses.

The wrapper reads response.headers.get("Content-Type")[0], so a response
without a Content-Type (common/redirect.py and other handlers that only
redirect) raises IndexError and is served as a 500. Such a response is not
HTML and has nothing to inject into, so it goes out unchanged. The pinned
third_party/wpt checkout is not patched in place.

wpt_server.py runs this with the wpt checkout as the working directory.
`wpt serve` starts its server processes with the spawn start method, which
imports this main module again in each of them, so the fix is installed at
import time rather than under __main__.
"""
import copy
import os
import sys

sys.path.insert(0, os.getcwd())

from tools.serve import serve  # noqa: E402

_inject = serve.HtmlScriptInjectorHandlerWrapper.__call__


def _inject_into_typed_responses(self, request, response):
    # The handler runs here, outside the injector, so its own errors still
    # surface as a 500; the injector then gets a no-op handler.
    self.wrap(request, response)
    if (isinstance(response.headers, serve.ResponseHeaders) and
            not response.headers.get("Content-Type")):
        return response
    injector = copy.copy(self)
    injector.wrap = lambda request, response: None
    return _inject(injector, request, response)


serve.HtmlScriptInjectorHandlerWrapper.__call__ = _inject_into_typed_responses

if __name__ == "__main__":
    import multiprocessing
    from tools.wpt import wpt
    # wpt needs spawn; a site hook that forces another start method for this
    # (non-wpt) script would otherwise make wpt.main() refuse to start.
    multiprocessing.set_start_method("spawn", force=True)
    wpt.main()

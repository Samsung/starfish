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

More gaps are closed here. The injector inserts at a character offset
into the raw bytes, so a page starting with a UTF-8 BOM was split three
bytes early; the BOM is set aside while injecting. It leaves a page alone on
any tokenizer error, including an invalid code point, so a crashtest page
it skipped gets the script after its doctype. And it only rewrites
text/html, so an XHTML/XML/SVG crashtest never got the bridge and could not
report completion; such a page, requested with the crashtest query marker
(the marker keeps XML subresources and testharness pages untouched), gets
the script at its root element (see _inject_into_xml).

wpt_server.py runs this with the wpt checkout as the working directory.
`wpt serve` starts its server processes with the spawn start method, which
imports this main module again in each of them, so the fix is installed at
import time rather than under __main__.
"""
import copy
import os
import re
import sys

sys.path.insert(0, os.getcwd())

from tools.serve import serve  # noqa: E402

_inject = serve.HtmlScriptInjectorHandlerWrapper.__call__


_BOM = b"\xef\xbb\xbf"
_XML_TYPES = {b"application/xhtml+xml", b"application/xml", b"text/xml",
              b"image/svg+xml"}
# Must match wpt_runner.py's CRASHTEST_QUERY.
_CRASHTEST_QUERY = re.compile(r"(^|&)__starfish_crashtest=1(&|$)")
# The root element's start tag: the first tag that is not a declaration,
# processing instruction or comment; attribute values may contain '>'.
_ROOT_START_TAG = re.compile(
    rb"<[A-Za-z][^>\"']*(?:(?:\"[^\"]*\"|'[^']*')[^>\"']*)*>")
# Leading whitespace and comments plus the doctype, if any: where a script
# can go without changing the document's mode.
_HTML_PROLOGUE = re.compile(rb"(?:\s|<!--.*?-->)*(?:<!doctype[^>]*>)?",
                            re.IGNORECASE | re.DOTALL)


def _inject_into_xml(self, request, response):
    if not _CRASHTEST_QUERY.search(request.url_parts.query):
        return response
    body = b"".join(response.iter_content(read_file=True))
    tag = _ROOT_START_TAG.search(body)
    if tag and not tag.group().endswith(b"/>"):
        # The engine parses XML MIME types with its HTML parser, where a
        # script inside an <svg> or <math> root is foreign content and never
        # runs, so only an <html> root takes it as a child. The
        # comment-wrapped CDATA section is script text to the HTML parser
        # and keeps '<' and '&' literal for an XML parser.
        at = tag.end() if re.match(rb"<html[\s>]", tag.group()) else tag.start()
        body = (body[:at] +
                b'<script xmlns="http://www.w3.org/1999/xhtml">//<![CDATA[\n' +
                self.inject + b"\n//]]></script>" + body[at:])
    response.content = body
    return response


def _inject_into_typed_responses(self, request, response):
    # The handler runs here, outside the injector, so its own errors still
    # surface as a 500; the injector then gets a no-op handler.
    self.wrap(request, response)
    if not isinstance(response.headers, serve.ResponseHeaders):
        return response
    content_type = response.headers.get("Content-Type")
    if not content_type:
        return response
    if (not isinstance(response.content, (bytes, str, serve.IOBase)) and
            not hasattr(response, "read")):
        return response
    if content_type[0].split(b";")[0].strip() in _XML_TYPES:
        return _inject_into_xml(self, request, response)
    if content_type[0] != b"text/html":
        return response
    body = b"".join(response.iter_content(read_file=True))
    bom = body.startswith(_BOM)
    if bom:
        body = body[len(_BOM):]
    response.content = body
    injector = copy.copy(self)
    injector.wrap = lambda request, response: None
    response = _inject(injector, request, response)
    if (response.content == body and
            _CRASHTEST_QUERY.search(request.url_parts.query)):
        # The upstream injector gives up on any tokenizer error, which html5lib
        # also reports for invalid code points anywhere in the first chunk.
        at = _HTML_PROLOGUE.match(response.content).end()
        response.content = (response.content[:at] + b"<script>\n" +
                            self.inject + b"\n</script>\n" +
                            response.content[at:])
    if bom:
        response.content = _BOM + response.content
    return response


serve.HtmlScriptInjectorHandlerWrapper.__call__ = _inject_into_typed_responses

if __name__ == "__main__":
    import multiprocessing
    from tools.wpt import wpt
    # wpt needs spawn; a site hook that forces another start method for this
    # (non-wpt) script would otherwise make wpt.main() refuse to start.
    multiprocessing.set_start_method("spawn", force=True)
    wpt.main()

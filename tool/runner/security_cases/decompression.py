"""Content-encoded responses whose decoded size is capped."""

import zlib

from . import Case, Suite


def gzip(chunk, count):
    compressor = zlib.compressobj(wbits=31)
    body = b"".join(compressor.compress(chunk) for _ in range(count))
    return body + compressor.flush()


def cases(context):
    # 80 MiB of zeros in about 80 KB of gzip, past the 64 MiB cap, and a
    # small body well under it.
    bodies = {
        "/decompression/bomb": gzip(bytes(1024 * 1024), 80),
        "/decompression/small": gzip(b"a" * 1000, 1),
    }

    def gzipped(handler):
        body = bodies[handler.path]
        handler.send_response(200)
        handler.send_header("Content-Type", "text/plain")
        handler.send_header("Content-Encoding", "gzip")
        handler.send_header("Content-Length", str(len(body)))
        handler.end_headers()
        handler.wfile.write(body)

    for path in bodies:
        context.add_route(path, gzipped)

    yield Case("decoded-size-limit", context.http(
        "assertion/security/decompression-limit.html"), timeout=30)


SUITE = Suite("decompression", "Decoded size of content-encoded responses",
              cases)

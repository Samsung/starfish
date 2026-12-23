"""Same-origin policy cases; the cross origin is localhost on this server."""

import http.server
import threading
from urllib.parse import parse_qs, urlencode, urlsplit

from . import Case, Suite


def cases(context):
    # The server binds 127.0.0.1 only; "localhost" reaches the same socket
    # but is a different origin.
    cross = context.base_url.replace("127.0.0.1", "localhost", 1)

    def text_plain_css(handler):
        body = context.read("fixtures/security/web-origin.css").encode()
        handler.send_response(200)
        handler.send_header("Content-Type", "text/plain")
        handler.send_header("Content-Length", str(len(body)))
        handler.end_headers()
        handler.wfile.write(body)

    context.add_route("/web-origin/text-plain.css", text_plain_css)

    def typed_css(handler):
        ctype = parse_qs(urlsplit(handler.path).query)["type"][0]
        reply(handler, context.read("fixtures/security/web-origin.css").encode(),
              headers=(("Content-Type", ctype),))

    context.add_route("/web-origin/typed.css", typed_css)

    def reply(handler, body=b"", status=200, headers=()):
        handler.send_response(status)
        for name, value in headers:
            handler.send_header(name, value)
        handler.send_header("Content-Length", str(len(body)))
        handler.end_headers()
        handler.wfile.write(body)

    def frame_policy(handler):
        page = context.read("assertion/security/file-origin-policy.html")
        reply(handler, page.encode(), headers=(
            ("Content-Type", "text/html"),
            ("Content-Security-Policy", "child-src 'none'; frame-src 'self'"),
        ))

    context.add_route("/web-origin/frame-policy", frame_policy)

    # OPTIONS refuses a preflight (no CORS headers), DELETE records that it
    # arrived, GET reports whether it did.
    deleted = set()

    def request_guard(handler):
        key = parse_qs(urlsplit(handler.path).query).get("id", [""])[0]
        if handler.command == "DELETE":
            deleted.add(key)
        if handler.command == "GET":
            reply(handler, b"1" if key in deleted else b"0")
        else:
            reply(handler, status=204)

    context.add_route("/web-origin/request-guard", request_guard,
                      ("GET", "OPTIONS", "DELETE"))

    def echo_referer(handler):
        reply(handler, handler.headers.get("Referer", "").encode(),
              headers=(("Access-Control-Allow-Origin", "*"),
                       ("Content-Type", "text/plain")))

    context.add_route("/web-origin/echo-referer", echo_referer,
                      ("GET", "POST"))

    # Without an Authorization header it asks for Basic credentials, which a
    # user agent sends from the URL on the retry; see url-credentials-mode.
    def echo_authorization(handler):
        auth = handler.headers.get("Authorization", "")
        acao = ("Access-Control-Allow-Origin", "*")
        if not auth:
            reply(handler, status=401,
                  headers=(acao, ("WWW-Authenticate", 'Basic realm="test"')))
            return
        reply(handler, auth.encode(), headers=(acao,))

    context.add_route("/web-origin/echo-authorization", echo_authorization)

    def redirect(handler):
        query = parse_qs(urlsplit(handler.path).query)
        headers = [("Location", query["to"][0])]
        if "cors" in query:
            headers.append(("Access-Control-Allow-Origin", "*"))
        reply(handler, status=302, headers=headers)

    context.add_route("/web-origin/redirect", redirect)

    # Serves a WebVTT file to any origin and records the id; ?read= reports
    # whether that id was requested.
    vtt_ids = set()

    def vtt(handler):
        query = parse_qs(urlsplit(handler.path).query)
        if "read" in query:
            reply(handler, b"1" if query["read"][0] in vtt_ids else b"0")
            return
        vtt_ids.add(query["id"][0])
        reply(handler, b"WEBVTT\n\n00:00.000 --> 00:01.000\nx\n",
              headers=(("Content-Type", "text/vtt"),
                       ("Access-Control-Allow-Origin", "*")))

    context.add_route("/web-origin/vtt", vtt)

    def target(handler):
        reply(handler, b"LEAK", headers=(("Access-Control-Allow-Origin", "*"),))

    context.add_route("/web-origin/target", target)

    def no_content(handler):
        reply(handler, status=204,
              headers=(("Access-Control-Allow-Origin", "*"),))

    context.add_route("/web-origin/no-content", no_content)

    def queued_history(handler):
        body = context.read("assertion/security/history-queued-traversal.html")
        reply(handler, body.encode(), headers=(("Content-Type", "text/html"),))

    for suffix in "abc":
        context.add_route("/web-origin/queued-history-" + suffix, queued_history)
    yield Case("history-queued-traversal",
               context.http("web-origin/queued-history-a"))

    # A page right under the root, whose cookie default-path is "/".
    def root_page(handler):
        reply(handler,
              context.read("assertion/security/cookie-default-path.html")
              .encode(), headers=(("Content-Type", "text/html"),))

    context.add_route("/cookie-default-path.html", root_page)

    def echo_origin(handler):
        origin = handler.headers.get("Origin", "")
        reply(handler, origin.encode(),
              headers=(("Access-Control-Allow-Origin", origin or "*"),))

    context.add_route("/web-origin/echo-origin", echo_origin)

    yield Case("worker-same-origin", context.http(
        "assertion/security/worker-origin.html?cross=" + cross))
    yield Case("idb-origin-isolation", context.http(
        "assertion/security/idb-origin.html?cross=" + cross))
    yield Case("sw-register-cross-origin", context.http(
        "assertion/security/sw-register-origin.html?cross=" + cross))
    yield Case("history-base-url", context.http(
        "assertion/security/history-base-url.html?cross=" + cross))
    yield Case("cssom-origin-clean", context.http(
        "assertion/security/cssom-origin-clean.html?cross=" + cross))
    yield Case("request-guard", context.http(
        "assertion/security/request-guard.html?cross=" + cross))
    yield Case("referrer-default", context.http(
        "assertion/security/referrer-default.html?cross=" + cross))
    yield Case("meta-referrer-keeps-policy", context.http(
        "assertion/security/meta-referrer-keeps-policy.html?cross=" + cross))
    yield Case("navigation-referrer-policy", context.http(
        "assertion/security/navigation-referrer-policy.html"), timeout=10)
    yield Case("url-credentials-mode", context.http(
        "assertion/security/url-credentials-mode.html?cross=" + cross))
    yield Case("same-origin-mode", context.http(
        "assertion/security/same-origin-mode.html?cross=" + cross))
    yield Case("cookie-domain", context.http(
        "assertion/security/cookie-domain.html?cross=" + cross))
    yield Case("cookie-default-path", context.http("cookie-default-path.html"))
    yield Case("stylesheet-mime-quirks", context.http(
        "assertion/security/stylesheet-mime-quirks.html?cross=" + cross))
    yield Case("cors-redirect-hop", context.http(
        "assertion/security/cors-redirect-hop.html?cross=" + cross))
    yield Case("csp-frame-src-precedence", context.http(
        "web-origin/frame-policy?action=frame&file=/fixtures/security/file-origin-target.html"))
    frame_target = "/fixtures/security/file-origin-target.html"
    for name, destination, allowed in (
        ("relative", frame_target, "true"),
        ("cross-origin", cross + frame_target, "false"),
    ):
        redirect_url = "/web-origin/redirect?" + urlencode({"to": destination})
        query = urlencode({"action": "frame", "file": redirect_url,
                           "allowed": allowed})
        yield Case("csp-frame-redirect-" + name,
                   context.http("web-origin/frame-policy?" + query))
    yield Case("csp-connect-src", context.http(
        "assertion/security/csp-connect-src.html?cross=" + cross))
    yield Case("csp-connect-src-redirect-path", context.http(
        "assertion/security/csp-connect-src-redirect-path.html?cross=" +
        cross))
    # 127.1.0.1 is loopback too, and shares its last two labels ("0.1")
    # with 127.0.0.1, which an origin-domain heuristic once matched.
    class Sibling(http.server.BaseHTTPRequestHandler):
        def log_message(self, *args):
            pass

        def do_GET(self):
            reply(self, b"<p>sibling</p>",
                  headers=(("Content-Type", "text/html"),))

    sibling = http.server.ThreadingHTTPServer(("127.1.0.1", 0), Sibling)
    threading.Thread(target=sibling.serve_forever, daemon=True).start()
    context.fixtures.callback(sibling.server_close)
    context.fixtures.callback(sibling.shutdown)
    yield Case("sibling-host-frame", context.http(
        "assertion/security/origin-boundaries.html?case=cross-origin-frame"
        "&cross=http://127.1.0.1:%d" % sibling.server_port))
    for name in ("cross-origin-frame", "base-href-referrer",
                 "blob-url-origin"):
        yield Case(name, context.http(
            "assertion/security/origin-boundaries.html?case=" + name +
            "&cross=" + cross))


SUITE = Suite("web-origin", "Same-origin policy across web origins", cases)

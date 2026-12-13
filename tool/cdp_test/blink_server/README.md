# Blink CDP test server

Apache serves the pinned Blink HTTP tests at `http://127.0.0.1:8000`, including
static files, PHP, Perl, and CGI. The browser connects directly. Starfish
internal tests use a different server.

From a reviewed Starfish checkout, fetch Blink and build a local image:

```sh
./tool/blink/fetch.sh
bash tool/cdp_test/blink_server/build.sh "$APPROVED_BASE" starfish-blink:local
```

The base must include Apache, PHP CGI, and Perl. The build uses the Blink
commit pinned by Starfish. The health check reports that commit automatically.
When Blink changes, fetch and rebuild. Update the pinned CI image after
verifying the new server.

Run the server as non-root with a read-only filesystem. In CI, keep it on the
private job network and do not publish its port. Do not mount credentials or
the PR checkout into the server. CI forwards the loopback origin to the
service so Blink test expectations stay unchanged.

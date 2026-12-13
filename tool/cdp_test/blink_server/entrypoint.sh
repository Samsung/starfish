#!/bin/sh
set -eu
php-cgi -c /service/assets/conf/php.ini -b 127.0.0.1:19000 &
php_pid=$!
apache2 -DFOREGROUND -f /service/httpd.conf &
apache_pid=$!
stop() {
    kill "$apache_pid" "$php_pid" 2>/dev/null || true
    wait "$apache_pid" 2>/dev/null || true
    wait "$php_pid" 2>/dev/null || true
}
trap 'stop; exit 0' TERM INT
# A failed PHP backend must make the container unhealthy rather than silently
# leaving an Apache-only service running.
while kill -0 "$apache_pid" 2>/dev/null && kill -0 "$php_pid" 2>/dev/null; do
    sleep 1 & wait $! || true
done
stop
exit 1

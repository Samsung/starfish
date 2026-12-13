"""Connection contract for the pinned Blink HTTP test server."""

from http.client import HTTPConnection, HTTPException
import json

HOST = '127.0.0.1'
PORT = 8000
ORIGIN = f'http://{HOST}:{PORT}'
HEALTH_PATH = '/__starfish_blink_health'


class ServiceError(RuntimeError):
    """The server is unavailable or incompatible with this runner."""


def verify(revision):
    """Check compatibility; image provenance must be enforced by the runner."""
    connection = HTTPConnection(HOST, PORT, timeout=5)
    try:
        connection.request('GET', HEALTH_PATH, headers={'Connection': 'close'})
        response = connection.getresponse()
        body = response.read(4097)
        identity = json.loads(body.decode('utf-8'))
        if (response.status != 200 or len(body) > 4096 or
                identity != {'blink': revision}):
            raise ServiceError('Blink test server revision mismatch')
    except (OSError, HTTPException, UnicodeDecodeError, ValueError) as error:
        raise ServiceError('Blink test server health check failed: %s' % error) from error
    finally:
        connection.close()

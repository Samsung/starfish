import asyncio
import unittest
from unittest.mock import patch

from driver import service_proxy


class ServiceProxyTest(unittest.IsolatedAsyncioTestCase):
    async def test_forwards_request_and_response(self):
        async def upstream(reader, writer):
            data = await reader.readexactly(4)
            writer.write(data.upper())
            await writer.drain()
            writer.close()
            await writer.wait_closed()

        server = await asyncio.start_server(upstream, '127.0.0.1', 0)
        port = server.sockets[0].getsockname()[1]
        connect = asyncio.open_connection

        async def connect_service(host, service_port):
            self.assertEqual((host, service_port), ('cdp-test-server', 8000))
            return await connect('127.0.0.1', port)

        with patch.object(service_proxy.asyncio, 'open_connection', connect_service):
            proxy = await asyncio.start_server(service_proxy.forward, '127.0.0.1', 0)
            proxy_port = proxy.sockets[0].getsockname()[1]
            reader, writer = await connect('127.0.0.1', proxy_port)
            writer.write(b'test')
            await writer.drain()
            self.assertEqual(await asyncio.wait_for(reader.readexactly(4), 2), b'TEST')
            writer.close()
            await writer.wait_closed()
            proxy.close()
            await proxy.wait_closed()
        server.close()
        await server.wait_closed()

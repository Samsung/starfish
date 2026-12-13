#!/usr/bin/env python3
"""Forward the Blink loopback origin to the CI service container."""

import asyncio


async def copy(reader, writer):
    try:
        while data := await reader.read(65536):
            writer.write(data)
            await writer.drain()
        if writer.can_write_eof():
            writer.write_eof()
    except (ConnectionError, OSError):
        pass


async def forward(reader, writer):
    try:
        upstream_reader, upstream_writer = await asyncio.open_connection(
            'cdp-test-server', 8000)
    except OSError:
        writer.close()
        await writer.wait_closed()
        return
    try:
        await asyncio.gather(copy(reader, upstream_writer),
                             copy(upstream_reader, writer))
    finally:
        upstream_writer.close()
        writer.close()
        await asyncio.gather(upstream_writer.wait_closed(), writer.wait_closed(),
                             return_exceptions=True)


async def main():
    server = await asyncio.start_server(forward, '127.0.0.1', 8000)
    async with server:
        await server.serve_forever()


if __name__ == '__main__':
    asyncio.run(main())

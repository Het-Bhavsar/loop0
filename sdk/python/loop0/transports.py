import asyncio
from . import protocol as p


class BleTransport:
    """Bluetooth through bleak (pip install bleak). Pairing is required: the phone or PC will ask."""
    def __init__(self, address=None, scan_seconds=10):
        self.address, self.scan, self.c = address, scan_seconds, None

    async def open(self, on_frame, on_close=lambda: None):
        from bleak import BleakClient, BleakScanner
        dev = self.address or await BleakScanner.find_device_by_filter(lambda d, a: p.UUID_SERVICE in a.service_uuids, timeout=self.scan)
        if dev is None:
            raise RuntimeError("no LOOPØ band found")
        self.c = BleakClient(dev, disconnected_callback=lambda _: on_close())
        await self.c.connect()
        await self.c.start_notify(p.UUID_EVENT, lambda _, data: on_frame(bytes(data)))

    async def send(self, frame):
        await self.c.write_gatt_char(p.UUID_COMMAND, frame, response=True)

    async def close(self):
        if self.c:
            await self.c.disconnect()


class SimTransport:
    """Runs firmware/tests/band_sim: the real firmware core with made-up signals."""
    def __init__(self, path, speed=1, charging=False, frame_on_skin=False):
        self.args, self.proc, self.task = [path, str(speed), "1" if charging else "0", "1" if frame_on_skin else "0"], None, None

    async def open(self, on_frame, on_close=lambda: None):
        self.proc = await asyncio.create_subprocess_exec(*self.args, stdin=asyncio.subprocess.PIPE, stdout=asyncio.subprocess.PIPE)
        async def pump():
            try:
                while True:
                    n = int.from_bytes(await self.proc.stdout.readexactly(2), "little")
                    on_frame(await self.proc.stdout.readexactly(n))
            except (asyncio.IncompleteReadError, ConnectionError):
                on_close()
        self.task = asyncio.create_task(pump())

    async def send(self, frame):
        self.proc.stdin.write(len(frame).to_bytes(2, "little") + frame)
        await self.proc.stdin.drain()

    async def close(self):
        if self.proc.returncode is None:
            self.proc.kill()
        await self.proc.wait()
        self.task.cancel()

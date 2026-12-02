#!/usr/bin/env python3
import argparse
import asyncio
import json
import socket
import time
import urllib.error
import urllib.parse
import urllib.request
from dataclasses import dataclass
from typing import Any, Optional

try:
    from websockets.asyncio.server import ServerConnection, serve
except Exception:
    from websockets.server import WebSocketServerProtocol as ServerConnection  # type: ignore
    from websockets import serve  # type: ignore


@dataclass
class TestConfig:
    host: str
    port: int
    path: str
    advertise_ip: str
    udp_port: int
    discovery_mode: str
    device_host: Optional[str]
    connect_interval: float
    central_name: str
    target_mac: Optional[str]
    ack_timeout: float
    wait_client_timeout: float


def monotonic_ms() -> int:
    return int(time.monotonic() * 1000) & 0xFFFFFFFF


def make_cmd(seq: int, ts: int, cmd: str, payload: Optional[dict[str, Any]] = None, mac: Optional[str] = None) -> str:
    obj: dict[str, Any] = {
        "type": "cmd",
        "cmd": cmd,
        "seq": seq,
        "ts": ts,
    }
    if payload is not None:
        obj["payload"] = payload
    if mac:
        obj["mac"] = mac
    return json.dumps(obj, separators=(",", ":"))


class Session:
    def __init__(self, ws: ServerConnection, cfg: TestConfig):
        self.ws = ws
        self.cfg = cfg

    async def recv_json(self, timeout: float) -> dict[str, Any]:
        raw = await asyncio.wait_for(self.ws.recv(), timeout=timeout)
        if isinstance(raw, bytes):
            raw = raw.decode("utf-8", errors="replace")
        return json.loads(raw)

    async def wait_for_type(self, msg_type: str, timeout: float) -> dict[str, Any]:
        deadline = time.monotonic() + timeout
        while True:
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError(f"Timeout waiting for message type={msg_type}")
            obj = await self.recv_json(left)
            if obj.get("type") == msg_type:
                return obj
            print(f"[RX] Ignored type={obj.get('type')} msg={obj}")

    async def wait_ack_seq(self, seq: int, timeout: float) -> tuple[dict[str, Any], float]:
        t0 = time.monotonic()
        deadline = t0 + timeout
        while True:
            left = deadline - time.monotonic()
            if left <= 0:
                raise TimeoutError(f"Timeout waiting ACK seq={seq}")
            obj = await self.recv_json(left)
            if obj.get("type") == "ack" and int(obj.get("seq", -1)) == seq:
                return obj, (time.monotonic() - t0) * 1000.0
            print(f"[RX] Ignored while waiting ack seq={seq}: {obj}")

    async def send_json(self, obj: dict[str, Any]) -> None:
        payload = json.dumps(obj, separators=(",", ":"))
        await self.ws.send(payload)
        print(f"[TX] {payload}")

    async def send_text(self, payload: str) -> None:
        await self.ws.send(payload)
        print(f"[TX] {payload}")

    async def bootstrap(self) -> tuple[str, str]:
        print("[STEP] Waiting register from device...")
        register = await self.wait_for_type("register", timeout=self.cfg.wait_client_timeout)
        dev_name = str(register.get("name", "unknown"))
        dev_mac = str(register.get("mac", "unknown"))
        print(f"[OK] Device register: name={dev_name} mac={dev_mac}")

        approved = {
            "type": "approved",
            "name": self.cfg.central_name,
            "mac": dev_mac,
            "timestamp": monotonic_ms(),
        }
        await self.send_json(approved)
        print("[OK] approved sent")
        return dev_name, dev_mac

    async def get_device_millis(self, seq: int = 9000) -> int:
        hb = {
            "type": "hb",
            "seq": seq,
            "ts": monotonic_ms(),
        }
        await self.send_json(hb)
        ack = await self.wait_for_type("hb_ack", timeout=self.cfg.ack_timeout)
        ts_client = int(ack.get("ts_client", 0))
        print(f"[OK] hb_ack ts_client={ts_client} ts_server_echo={ack.get('ts_server')} seq={ack.get('seq')}")
        return ts_client

    async def run_case_cmd(self, seq: int, cmd_name: str, label: str, mac: Optional[str], target_ts: Optional[int] = None) -> None:
        payload = {"timestamp": target_ts} if target_ts is not None else None
        cmd = make_cmd(seq=seq, ts=monotonic_ms(), cmd=cmd_name, payload=payload, mac=mac)
        await self.send_text(cmd)
        ack_obj, ack_ms = await self.wait_ack_seq(seq=seq, timeout=self.cfg.ack_timeout)
        print(f"[CASE {label}] ACK in {ack_ms:.1f} ms -> {ack_obj}")


async def run_tests(cfg: TestConfig) -> None:
    connected = asyncio.Event()
    done = asyncio.Event()
    shutdown_udp = asyncio.Event()
    shutdown_http = asyncio.Event()

    ws_url = f"ws://{cfg.advertise_ip}:{cfg.port}{cfg.path}"

    async def discovery_ack_loop() -> None:
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        sock.bind((cfg.host, cfg.udp_port))
        sock.setblocking(False)
        loop = asyncio.get_running_loop()
        print(f"[BOOT] Discovery ACK UDP on {cfg.host}:{cfg.udp_port} -> ws_url={ws_url}")

        try:
            while not shutdown_udp.is_set():
                try:
                    data, addr = await asyncio.wait_for(loop.sock_recvfrom(sock, 2048), timeout=0.5)
                except TimeoutError:
                    continue
                except asyncio.TimeoutError:
                    continue

                text = data.decode("utf-8", errors="replace")
                try:
                    obj = json.loads(text)
                except Exception:
                    continue

                if obj.get("type") != "discover":
                    continue

                ack = {"type": "ack", "ws_url": ws_url}
                payload = json.dumps(ack, separators=(",", ":")).encode("utf-8")
                await loop.sock_sendto(sock, payload, (addr[0], cfg.udp_port))
                print(f"[DISCOVERY] discover from {addr[0]}:{addr[1]} -> ack sent to {addr[0]}:{cfg.udp_port}")
        finally:
            sock.close()

    def _resolve_device_host(host: str) -> Optional[str]:
        try:
            return socket.gethostbyname(host)
        except Exception:
            return None

    def _http_connect_once(base_host: str) -> bool:
        ip = _resolve_device_host(base_host)
        if not ip:
            print(f"[HTTP] Resolve failed for host '{base_host}'")
            return False

        base_url = f"http://{ip}"
        payload = json.dumps({"ws_url": ws_url}).encode("utf-8")
        headers = {"Content-Type": "application/json"}

        post_req = urllib.request.Request(
            url=f"{base_url}/api/connect",
            data=payload,
            headers=headers,
            method="POST",
        )

        try:
            with urllib.request.urlopen(post_req, timeout=2.0) as resp:
                body = resp.read().decode("utf-8", errors="replace")
                print(f"[HTTP] POST /api/connect -> {resp.status} {body}")
                return 200 <= resp.status < 300
        except urllib.error.HTTPError as exc:
            body = exc.read().decode("utf-8", errors="replace")
            print(f"[HTTP] POST /api/connect -> {exc.code} {body}")
        except Exception as exc:
            print(f"[HTTP] POST /api/connect failed: {exc}")

        # Fallback GET for compatibility with other centralizer implementations.
        # Firmware Discovery.cpp currently supports POST only.
        encoded_ws = urllib.parse.quote(ws_url, safe="")
        get_url = f"{base_url}/api/connect?ws_url={encoded_ws}"
        try:
            with urllib.request.urlopen(get_url, timeout=2.0) as resp:
                body = resp.read().decode("utf-8", errors="replace")
                print(f"[HTTP] GET /api/connect?ws_url=... -> {resp.status} {body}")
                return 200 <= resp.status < 300
        except urllib.error.HTTPError as exc:
            body = exc.read().decode("utf-8", errors="replace")
            print(f"[HTTP] GET /api/connect?ws_url=... -> {exc.code} {body}")
        except Exception as exc:
            print(f"[HTTP] GET /api/connect failed: {exc}")

        return False

    async def http_connect_loop() -> None:
        if not cfg.device_host:
            print("[HTTP] Skipped: no --device-host provided")
            return

        print(f"[BOOT] HTTP connect loop -> device={cfg.device_host}, interval={cfg.connect_interval:.1f}s, ws_url={ws_url}")
        while not shutdown_http.is_set():
            ok = await asyncio.to_thread(_http_connect_once, cfg.device_host)
            if ok:
                print("[HTTP] Connect request accepted by device")
            await asyncio.sleep(cfg.connect_interval)

    async def handler(ws: ServerConnection) -> None:
        connected.set()
        print("[OK] Device connected to fake central")
        session = Session(ws, cfg)
        try:
            _, dev_mac = await session.bootstrap()
            target_mac = cfg.target_mac or dev_mac

            ts0 = await session.get_device_millis(seq=9001)

            await session.run_case_cmd(seq=1001, cmd_name="start", target_ts=(ts0 + 2000) & 0xFFFFFFFF, label="START FUTURE +2000ms", mac=target_mac)

            await asyncio.sleep(0.3)
            ts1 = await session.get_device_millis(seq=9002)
            late_target = (ts1 - 100) & 0xFFFFFFFF
            await session.run_case_cmd(seq=1002, cmd_name="start", target_ts=late_target, label="START LATE -100ms", mac=target_mac)

            await asyncio.sleep(0.3)
            ts2 = await session.get_device_millis(seq=9003)
            await session.run_case_cmd(seq=1003, cmd_name="start", target_ts=(ts2 + 3000) & 0xFFFFFFFF, label="START RACE #1 (+3000)", mac=target_mac)
            await asyncio.sleep(0.2)
            ts3 = await session.get_device_millis(seq=9004)
            await session.run_case_cmd(seq=1004, cmd_name="start", target_ts=(ts3 + 1200) & 0xFFFFFFFF, label="START RACE #2 (+1200, should replace #1)", mac=target_mac)

            # === STOP/SKIP timed scenarios ===
            # Ensure game is running, then schedule STOP in future.
            await asyncio.sleep(0.5)
            ts4 = await session.get_device_millis(seq=9005)
            await session.run_case_cmd(seq=1005, cmd_name="start", target_ts=(ts4 - 50) & 0xFFFFFFFF, label="START IMMEDIATE before STOP", mac=target_mac)
            await asyncio.sleep(0.2)
            ts5 = await session.get_device_millis(seq=9006)
            await session.run_case_cmd(seq=1006, cmd_name="stop", target_ts=(ts5 + 1200) & 0xFFFFFFFF, label="STOP FUTURE +1200ms", mac=target_mac)
            await asyncio.sleep(1.6)

            # SKIP timed while no game running: should be ignored at execution time.
            ts6 = await session.get_device_millis(seq=9007)
            await session.run_case_cmd(seq=1007, cmd_name="skip", target_ts=(ts6 + 1200) & 0xFFFFFFFF, label="SKIP FUTURE +1200ms (expected ignored if not ReloadTime)", mac=target_mac)
            await asyncio.sleep(1.6)

            # SKIP timed during ReloadTime: should apply.
            ts7 = await session.get_device_millis(seq=9008)
            await session.run_case_cmd(seq=1008, cmd_name="start", target_ts=(ts7 - 50) & 0xFFFFFFFF, label="START IMMEDIATE before SKIP", mac=target_mac)
            await asyncio.sleep(0.2)
            ts8 = await session.get_device_millis(seq=9009)
            await session.run_case_cmd(seq=1009, cmd_name="skip", target_ts=(ts8 + 1000) & 0xFFFFFFFF, label="SKIP FUTURE +1000ms (expected apply in ReloadTime)", mac=target_mac)
            await asyncio.sleep(1.4)

            print("\n[INFO] Tests sent. Check serial logs for:")
            print("  - START planifié")
            print("  - START pending remplacé")
            print("  - START déclenché")
            print("  - STOP planifié / STOP déclenché")
            print("  - SKIP planifié / SKIP déclenché")
            print("  - SKIP ignoré hors ReloadTime")
            print("[INFO] ACK should be immediate for all cases.")
        finally:
            done.set()

    print(f"[BOOT] Fake central WS on ws://{cfg.host}:{cfg.port}{cfg.path}")
    tasks: list[asyncio.Task] = []
    if cfg.discovery_mode in ("udp", "both"):
        tasks.append(asyncio.create_task(discovery_ack_loop()))
    if cfg.discovery_mode in ("http", "both"):
        tasks.append(asyncio.create_task(http_connect_loop()))

    async with serve(handler, cfg.host, cfg.port):
        try:
            await asyncio.wait_for(connected.wait(), timeout=cfg.wait_client_timeout)
        except TimeoutError:
            raise TimeoutError(
                "No device connected. Ensure the device is in STA mode and on the same network."
            )
        finally:
            shutdown_udp.set()
            shutdown_http.set()

        await done.wait()
        await asyncio.sleep(0.2)
    for task in tasks:
        await task


def detect_local_ip() -> str:
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        sock.connect(("8.8.8.8", 80))
        return sock.getsockname()[0]
    except Exception:
        return "127.0.0.1"
    finally:
        sock.close()


def parse_args() -> TestConfig:
    parser = argparse.ArgumentParser(description="Test START non-bloquant for CentralWebSocket client")
    parser.add_argument("--host", default="0.0.0.0", help="Host to bind WS server")
    parser.add_argument("--port", type=int, default=81, help="Port to bind WS server")
    parser.add_argument("--path", default="/ws", help="WS path expected by device")
    parser.add_argument("--advertise-ip", default=None, help="IP advertised in discovery ACK ws_url (default: auto detect local IP)")
    parser.add_argument("--udp-port", type=int, default=5000, help="UDP discovery port")
    parser.add_argument("--discovery-mode", choices=["udp", "http", "both"], default="both", help="How device gets ws_url")
    parser.add_argument("--device-host", default=None, help="Device host/IP for HTTP /api/connect (supports mDNS name)")
    parser.add_argument("--connect-interval", type=float, default=2.0, help="Seconds between HTTP connect retries")
    parser.add_argument("--central-name", default="TestCentral", help="Name sent in approved")
    parser.add_argument("--mac", default=None, help="Force target MAC in cmd (default: device MAC from register)")
    parser.add_argument("--ack-timeout", type=float, default=4.0, help="ACK timeout seconds")
    parser.add_argument("--wait-client-timeout", type=float, default=45.0, help="Wait max seconds for device connect")
    args = parser.parse_args()
    advertise_ip = args.advertise_ip or detect_local_ip()
    return TestConfig(
        host=args.host,
        port=args.port,
        path=args.path,
        advertise_ip=advertise_ip,
        udp_port=args.udp_port,
        discovery_mode=args.discovery_mode,
        device_host=args.device_host,
        connect_interval=args.connect_interval,
        central_name=args.central_name,
        target_mac=args.mac,
        ack_timeout=args.ack_timeout,
        wait_client_timeout=args.wait_client_timeout,
    )


def main() -> int:
    cfg = parse_args()
    try:
        asyncio.run(run_tests(cfg))
        print("\n[SUCCESS] Test scenario completed")
        return 0
    except KeyboardInterrupt:
        print("\n[ABORTED] Interrupted by user")
        return 130
    except Exception as exc:
        print(f"\n[ERROR] {exc}")
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

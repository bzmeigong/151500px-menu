"""Test the hidden shared Map dock over the real MenuHost stdin/stdout pipe.

Run has no Photoshop or application backend: python tools/test-shared-map-pipe.py
--exe <temporary or built MenuHost.exe> [--render-mode gpu] [--output evidence.json].
"""
import argparse
import hashlib
import json
from pathlib import Path
from queue import Empty, Queue
import subprocess
from threading import Thread


SESSION = "0123456789abcdef0123456789abcdef"
OTHER = "fedcba9876543210fedcba9876543210"
DRAFT = {
    "revision": "synthetic-map-pipe",
    "fill": {"kind": "gradient", "reverse": False, "opacity_stops": [],
             "stops": [{"location": 0, "midpoint": 50, "rgb": [22, 44, 96]},
                       {"location": 4096, "midpoint": 50, "rgb": [244, 216, 138]}]},
    "stroke": {"kind": "solid", "enabled": False},
}


def check(condition, detail):
    if not condition:
        raise AssertionError(detail)


def exercise(process, trace):
    replies = Queue()

    def read():
        try:
            while line := process.stdout.readline(65537):
                if len(line) > 65536:
                    raise ValueError("Oversized trial packet")
                replies.put(json.loads(line))
        except (OSError, ValueError) as error:
            replies.put(error)
        finally:
            replies.put(None)

    Thread(target=read, daemon=True).start()

    def write(packet):
        process.stdin.write(json.dumps(packet, ensure_ascii=True).encode("ascii") + b"\n")
        process.stdin.flush()
        trace.append({"input": packet})

    def expect(kind):
        try:
            value = replies.get(timeout=5)
        except Empty as error:
            raise AssertionError(f"No packet while waiting for {kind}") from error
        trace.append({"received": str(value) if isinstance(value, Exception) else value})
        check(isinstance(value, dict) and value.get("type") == kind, (kind, value))
        return value

    host = expect("gradient.shared.pipe.ready")["shared_dock"]
    check(host["session"] == SESSION and host["owner_pid"] == process.pid and
          host["hwnd"] == 0 and host["owner"] > 0 and host["epoch"] > 0, host)

    def packet(kind, scope, generation, **data):
        return {"type": kind, "map_mode": True, "map_generation": generation,
                "shared_dock": scope, **data}

    def request(kind, scope, generation, response, **data):
        write(packet(kind, scope, generation, **data))
        return expect(response)

    def rejected(kind, scope, generation, **data):
        result = request(kind, scope, generation, "gradient.shared.rejected", **data)
        check(result["for"] == kind, result)

    def same_peer(reply, scope, generation):
        check(reply["map_generation"] == generation and reply["shared_dock"] == scope, reply)

    def open_peer(generation):
        ready = request("gradient.open", host, generation, "gradient.shared.ready",
                        draft=DRAFT, base=DRAFT, phase="editing")
        scope = ready["shared_dock"]
        check(scope["hwnd"] not in (0, host["owner"]) and ready["vertices"] > 0 and
              scope == {**host, "hwnd": scope["hwnd"]} and ready["map_generation"] == generation, ready)
        return scope

    def probe_document(text, active_scope=None, generation=0):
        write({"type": "document", "name": text})
        write({"type": "gradient.shared.pipe.probe", "shared_dock": host})
        status = expect("gradient.shared.pipe.status")
        check(status["document"] == text and status["shared_dock"] == host and
              status["active_generation"] == generation and
              status["active_hwnd"] == (active_scope["hwnd"] if active_scope else 0), status)

    first, second = 27, 28
    rejected("gradient.open", {**host, "session": OTHER}, first, draft=DRAFT, base=DRAFT, phase="editing")
    rejected("gradient.open", {**host, "owner_pid": host["owner_pid"] + 1}, first,
             draft=DRAFT, base=DRAFT, phase="editing")
    first_peer = open_peer(first)
    rejected("gradient.open", host, second, draft=DRAFT, base=DRAFT, phase="editing")
    rejected("gradient.apply", first_peer, first)
    rejected("gradient.shared.pipe.apply", first_peer, first)
    rejected("gradient.arm", {**first_peer, "owner_pid": host["owner_pid"] + 1}, first)
    same_peer(request("gradient.arm", first_peer, first, "gradient.shared.armed"), first_peer, first)
    rejected("gradient.arm", first_peer, first)
    rejected("gradient.shared.pipe.apply", {**first_peer, "hwnd": host["owner"]}, first)
    rejected("gradient.shared.pipe.apply", first_peer, second)
    action = request("gradient.shared.pipe.apply", first_peer, first, "gradient.apply")
    same_peer(action, first_peer, first)
    check(action["draft"]["fill"]["stops"][0]["rgb"] == [64, 84, 112], action)

    rejected("gradient.close", first_peer, first)
    rejected("gradient.state", {**first_peer, "epoch": host["epoch"] + 1}, first, phase="closed")
    rejected("gradient.state", {**first_peer, "owner": 0}, first, phase="closed")
    rejected("gradient.state", first_peer, first, phase="editing")
    same_peer(request("gradient.state", first_peer, first, "gradient.shared.state", phase="applying"),
              first_peer, first)
    probe_document("main while Apply awaits terminal", first_peer, first)
    same_peer(request("gradient.state", first_peer, first, "gradient.shared.closed", phase="closed"),
              first_peer, first)

    rejected("gradient.open", host, first, draft=DRAFT, base=DRAFT, phase="editing")
    second_peer = open_peer(second)
    rejected("gradient.close", second_peer, first)
    rejected("gradient.close", {**second_peer, "hwnd": host["owner"]}, second)
    rejected("gradient.close", {**second_peer, "session": OTHER}, second)
    probe_document("main received document after stale close", second_peer, second)

    same_peer(request("gradient.arm", second_peer, second, "gradient.shared.armed"), second_peer, second)
    same_peer(request("gradient.close", second_peer, second, "gradient.cancel"), second_peer, second)
    rejected("gradient.close", second_peer, second)
    same_peer(request("gradient.state", second_peer, second, "gradient.shared.closed", phase="closing"),
              second_peer, second)
    probe_document("main received document after both peers closed")
    check(process.poll() is None, "Peer close stopped the main process")
    process.stdin.close()
    check(process.wait(timeout=5) == 0, "MenuHost did not exit normally after actual pipe EOF")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--render-mode", choices=("cpu", "gpu"), default="cpu")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    exe = args.exe.resolve(strict=True)
    flags = subprocess.CREATE_NO_WINDOW
    trace = []
    for invalid in (["--shared-map-pipe", SESSION],
                    ["--self-test-shared-surfaces", "--shared-map-pipe", "invalid"]):
        reply = subprocess.run([str(exe), *invalid], capture_output=True, timeout=5, creationflags=flags)
        check(reply.returncode == 2 and reply.stdout == b"", ("trial gate", reply.returncode))
    process = subprocess.Popen([str(exe), "--self-test-shared-surfaces", "--shared-map-pipe", SESSION,
                                "--render-mode", args.render_mode], stdin=subprocess.PIPE,
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, creationflags=flags)
    passed = False
    try:
        exercise(process, trace)
        passed = True
    finally:
        if process.poll() is None:
            process.kill()
            process.wait(timeout=5)
        stderr = process.stderr.read(65536).decode("utf-8", "replace")
        for stream in (process.stdin, process.stdout, process.stderr):
            stream.close()
        report = {"passed": passed, "returncode": process.returncode, "requested_renderer": args.render_mode,
                  "binary_sha256": hashlib.sha256(exe.read_bytes()).hexdigest(), "stderr": stderr, "trace": trace}
        if args.output:
            with args.output.open("x", encoding="utf-8") as out:
                json.dump(report, out, ensure_ascii=False, indent=2)
                out.write("\n")
        print(json.dumps({"passed": passed, "returncode": process.returncode, "events": len(trace)}))


if __name__ == "__main__":
    main()

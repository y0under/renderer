"""Exercise the recorded B0 output without third-party Python packages."""

import ast
import csv
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile


def table(path):
    with path.open(newline="") as stream:
        return list(csv.DictReader(stream))


def read_array(path):
    with path.open("rb") as stream:
        assert stream.read(8) == b"\x93NUMPY\x01\0"
        size, = struct.unpack("<H", stream.read(2))
        metadata = ast.literal_eval(stream.read(size).decode("ascii"))
        data = stream.read()
    assert not metadata["fortran_order"]
    assert metadata["shape"][:2] == (182, 326)
    assert len(data) == math.prod(metadata["shape"]) * int(metadata["descr"][-1])
    return metadata, data


def run(directory, start, count, performance=False):
    args = [sys.argv[1], "--scene", "S1", "--method", "B0", "--resolution", "326x182",
            "--start-frame", str(start), "--frames", str(count), "--output", str(directory)]
    args += ["--mode", "performance"] if performance else ["--capture", "1"]
    subprocess.run([*args, sys.argv[2]], check=True)
    manifest = json.loads((directory / "manifest.json").read_text())
    run_id = manifest["run_id"]
    assert manifest["method"] == "B0" and manifest["validation"] != performance
    assert (manifest["initial_width"], manifest["initial_height"]) == (326, 182)
    memory = table(directory / "memory.csv")
    assert len(memory) == 24
    total = sum(int(row["allocated_bytes"]) for row in memory)
    timings = table(directory / "timings.csv")
    assert len(timings) == count * 15
    for i, row in enumerate(timings):
        assert row["run_id"] == run_id and int(row["submission"]) == i // 15
        assert int(row["frame"]) == (start + i // 15) % 600
        assert int(row["memory_bytes"]) == total
        if row["available"] == "1":
            assert float(row["cpu_ms"] or row["gpu_ms"]) >= 0
        else:
            assert row["reason"] and not row["gpu_ms"]

    if performance:
        assert not (directory / "captures").exists()
        assert not (directory / "frames.csv").exists()
        return

    stats = table(directory / "frames.csv")
    assert len(stats) == count * 4
    assert {r["region"] for r in stats} == {"uniform", "pattern", "shaded", "floor"}
    frames = list((directory / "captures").iterdir())
    assert len(frames) == 1
    frame = frames[0]
    state = json.loads((frame / "state.json").read_text())
    assert state["run_id"] == run_id and state["frame"] == 1
    assert state["submission"] == (1 - start) % 600
    assert len(state["images"]) == 12
    arrays = {name: read_array(frame / name) for name in state["images"]}
    ids = [value for value, in struct.iter_unpack("<I", arrays["id.npy"][1])]
    metadata, data = arrays["attributes.npy"]
    attrs = list(struct.iter_unpack({"<f2": "<4e", "<f4": "<4f"}[metadata["descr"]], data))
    for obj, region in [(1, "uniform"), (2, "pattern"), (3, "shaded")]:
        row, = [r for r in stats if int(r["frame"]) == 1 and int(r["object_id"]) == obj]
        values = [a for a, oid in zip(attrs, ids) if oid == obj]
        assert row["region"] == region and int(row["valid_pixels"]) == len(values) > 0
        fraction = sum(c == 0 for x, y, w, c in values) / len(values)
        assert math.isclose(fraction, float(row["undefined_axis_fraction"]), abs_tol=1e-6)
        if obj == 1:
            assert fraction == 1 and abs(float(row["mean_width_px"]) - 4.5 * 182 / 1080) < 0.002
        if obj == 2:
            assert fraction < 1
    return arrays


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        # Reach frame 1 on opposite slots, once after a wrap, once after a fresh start.
        previous = run(root / "first", 599, 4)
        current = run(root / "second", 0, 2)
        assert previous == current, "Repeated capture differs across submissions"
        run(root / "performance", 0, 3, performance=True)

"""On-disk cache of real-space float32 grids (WAVECAR bands, CHGCAR/CHG components).

One entry = `<key>.bin` (float32, C-order, x slowest) + `<key>.json` (meta incl. "dims"). The key hashes the
source path, size and mtime plus the request parameters, so a changed source file never hits a stale entry.
Location: env DS_VOLUMETRIC_CACHE, else %LOCALAPPDATA%/DefectStudio/cache/volumetric. Size cap: env
DS_VOLUMETRIC_CACHE_MAX_GB (default 20), oldest entries evicted first. Only this cache's own files are deleted.
Cache I/O errors never fail a load: callers fall back to the uncached path.
"""
from __future__ import annotations

import hashlib
import json
import os
import re
import sys
import tempfile
from pathlib import Path

import numpy as np

_KEY = re.compile(r"^[0-9a-f]{40}$")


def cache_dir() -> Path:
    override = os.environ.get("DS_VOLUMETRIC_CACHE")
    if override:
        return Path(override)
    local = os.environ.get("LOCALAPPDATA")
    base = Path(local) / "DefectStudio" if local else Path.home() / ".cache" / "defectstudio"
    return base / "cache" / "volumetric"


def make_key(source, **params) -> str:
    path = Path(source).resolve()
    stat = path.stat()
    text = json.dumps([str(path).lower(), stat.st_size, stat.st_mtime_ns, params], sort_keys=True)
    return hashlib.sha1(text.encode()).hexdigest()


def lookup(key: str):
    """(bin path, meta) for a complete entry, else None. A hit refreshes the entry's mtime (LRU order)."""
    directory = cache_dir()
    bin_path, meta_path = directory / f"{key}.bin", directory / f"{key}.json"
    try:
        meta = json.loads(meta_path.read_text(encoding="utf-8"))
        if bin_path.stat().st_size != int(np.prod(meta["dims"])) * 4:
            return None
        os.utime(bin_path)
        os.utime(meta_path)
        return bin_path, meta
    except (OSError, ValueError, KeyError, TypeError):
        return None


def _write_atomic(target: Path, write) -> None:
    handle, temp = tempfile.mkstemp(dir=target.parent, prefix=".tmp_")
    os.close(handle)
    try:
        write(temp)
        os.replace(temp, target)
    except BaseException:
        Path(temp).unlink(missing_ok=True)
        raise


def store(key: str, grid, meta: dict):
    """Writes the entry; returns its .bin path, or None (warning on stderr) when the cache is not writable."""
    try:
        directory = cache_dir()
        directory.mkdir(parents=True, exist_ok=True)
        data = np.ascontiguousarray(grid, dtype=np.float32)
        full_meta = dict(meta, dims=list(data.shape))
        bin_path = directory / f"{key}.bin"
        _write_atomic(bin_path, data.tofile)
        _write_atomic(directory / f"{key}.json",
                      lambda p: Path(p).write_text(json.dumps(full_meta), encoding="utf-8"))
        evict()
        return bin_path
    except OSError as exc:
        print(f"volumetric cache: store failed: {exc}", file=sys.stderr)
        return None


def evict(max_bytes=None) -> None:
    if max_bytes is None:
        max_bytes = float(os.environ.get("DS_VOLUMETRIC_CACHE_MAX_GB", "20")) * 1024 ** 3
    entries = {}
    for path in cache_dir().glob("*.*"):
        if path.suffix in (".bin", ".json") and _KEY.match(path.stem):
            stat = path.stat()
            size, mtime = entries.get(path.stem, (0, 0))
            entries[path.stem] = (size + stat.st_size, max(mtime, stat.st_mtime))
    total = sum(size for size, _ in entries.values())
    for stem, (size, _) in sorted(entries.items(), key=lambda item: item[1][1]):
        if total <= max_bytes:
            break
        for suffix in (".bin", ".json"):
            (cache_dir() / f"{stem}{suffix}").unlink(missing_ok=True)
        total -= size

"""os.pread fallback for Windows: puntukas' WAVECAR reader calls os.pread, which Windows Python lacks.

The bridge scripts are single-threaded, so seek + read is equivalent. Import this before puntukas reads a WAVECAR.
ponytail: drop once puntukas has its own fallback.
"""
import os


def _pread(fd: int, length: int, offset: int) -> bytes:
    # os.open without O_BINARY gives a text-mode descriptor on Windows (reads stop at byte 0x1A).
    msvcrt.setmode(fd, os.O_BINARY)
    os.lseek(fd, offset, os.SEEK_SET)
    chunks = []
    while length > 0:
        chunk = os.read(fd, length)
        if not chunk:
            break
        chunks.append(chunk)
        length -= len(chunk)
    return b"".join(chunks)


if not hasattr(os, "pread"):
    import msvcrt

    os.pread = _pread

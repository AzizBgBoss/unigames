"""Serve a music directory as a plain-text playlist and transcoded PCM streams."""

from __future__ import annotations

import hashlib
import os
import shutil
import subprocess
import tempfile
import time
import unicodedata
from pathlib import Path

from flask import Flask, Response, abort, request, send_file


PORT = 8000
# Add or replace paths here. Relative paths are resolved from this script's folder.
MUSIC_DIRECTORIES = ["C:\\Users\\Aziz\\Music"]
SUPPORTED_EXTENSIONS = {
    ".mp3", ".wav", ".flac", ".ogg", ".opus", ".m4a", ".aac", ".wma",
    ".aiff", ".aif", ".mp4", ".webm",
}
ID_ALPHABET = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"
ID_LENGTH = 8
PCM_RATE = 32000
CACHE_DIRECTORY = Path(__file__).parent / "tmp"

app = Flask(__name__)


def ascii_text(value: str) -> str:
    """Convert display text to plain ASCII, dropping characters without equivalents."""
    normalized = unicodedata.normalize("NFKD", value)
    return normalized.encode("ascii", errors="ignore").decode("ascii")


def music_files() -> list[Path]:
    files: list[Path] = []
    for directory in MUSIC_DIRECTORIES:
        directory = Path(directory).expanduser().resolve()
        if not directory.is_dir():
            continue
        files.extend(
            path.resolve()
            for path in directory.rglob("*")
            if path.is_file() and path.suffix.lower() in SUPPORTED_EXTENSIONS
        )
    return sorted(set(files), key=lambda path: (path.name.casefold(), str(path).casefold()))


def song_id(path: Path) -> str:
    """Hash a filename into a fixed-width, case-sensitive base-62 ID."""
    digest = hashlib.blake2s(path.name.encode("utf-8"), digest_size=16).digest()
    value = int.from_bytes(digest, "big") % (len(ID_ALPHABET) ** ID_LENGTH)
    chars = [ID_ALPHABET[0]] * ID_LENGTH
    for position in range(ID_LENGTH - 1, -1, -1):
        value, digit = divmod(value, len(ID_ALPHABET))
        chars[position] = ID_ALPHABET[digit]
    return "".join(chars)


def song_index() -> dict[str, Path]:
    index: dict[str, Path] = {}
    for path in music_files():
        identifier = song_id(path)
        previous = index.get(identifier)
        if previous is not None and previous != path:
            raise RuntimeError(
                f"8-character song ID collision: {previous.name!r} and {path.name!r} "
                f"both map to {identifier}. Rename one file to resolve it."
            )
        index[identifier] = path
    return index


def filtered_songs() -> list[tuple[str, Path]]:
    """Sorted songs, narrowed by the optional ?q= words (ASCII, case-insensitive, all must match)."""
    songs = sorted(
        song_index().items(),
        key=lambda item: (item[1].stem.casefold(), item[1].name.casefold()),
    )
    words = ascii_text(request.args.get("q", "")).casefold().split()
    if words:
        songs = [
            item for item in songs
            if all(word in ascii_text(item[1].stem).casefold() for word in words)
        ]
    return songs


@app.get("/")
def playlist() -> Response:
    return make_playlist(filtered_songs())


@app.get("/<int:page>/")
def playlist_page(page: int) -> Response:
    songs = filtered_songs()
    page_count = max(1, (len(songs) + 7) // 8)
    page %= page_count
    start = page * 8
    return make_playlist(songs[start:start + 8])


def pcm_size(path: Path, identifier: str) -> int:
    """Return exact cached PCM bytes, or estimate them from the audio duration."""
    cached_pcm = CACHE_DIRECTORY / f"{identifier}.pcm"
    if cached_pcm.is_file():
        return cached_pcm.stat().st_size

    ffprobe = shutil.which("ffprobe")
    if ffprobe is None:
        return 0

    probes = [
        [ffprobe, "-v", "error", "-select_streams", "a:0", "-show_entries",
         "stream=duration", "-of", "default=noprint_wrappers=1:nokey=1", str(path)],
        [ffprobe, "-v", "error", "-show_entries", "format=duration", "-of",
         "default=noprint_wrappers=1:nokey=1", str(path)],
    ]
    for command in probes:
        try:
            result = subprocess.run(
                command, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                stderr=subprocess.DEVNULL, text=True, check=False,
            )
            if result.returncode == 0:
                for value in result.stdout.splitlines():
                    try:
                        duration = float(value.strip())
                        if duration >= 0:
                            return int(duration * PCM_RATE + 0.5)
                    except ValueError:
                        pass
        except OSError:
            return 0
    return 0


def make_playlist(songs: list[tuple[str, Path]]) -> Response:
    entries: list[str] = []
    for identifier, path in songs:
        title = ascii_text(path.stem).strip() or "Untitled"
        stream_url = f"http://{request.host}/pcm/{identifier}"
        size = pcm_size(path, identifier)
        entries.extend((title, ascii_text(stream_url), str(size)))
    body = "\n".join(entries)
    if body:
        body += "\n"
    return Response(body, content_type="text/plain; charset=us-ascii")


@app.get("/pcm/<identifier>")
def stream_pcm(identifier: str) -> Response:
    if len(identifier) != ID_LENGTH or any(char not in ID_ALPHABET for char in identifier):
        abort(404)
    path = song_index().get(identifier)
    if path is None:
        abort(404)

    CACHE_DIRECTORY.mkdir(parents=True, exist_ok=True)
    cached_pcm = CACHE_DIRECTORY / f"{identifier}.pcm"
    if not cached_pcm.is_file():
        ffmpeg = shutil.which("ffmpeg")
        if ffmpeg is None:
            return Response("ffmpeg was not found on PATH\n", status=500, mimetype="text/plain")

        temp_file = tempfile.NamedTemporaryFile(
            prefix=f".{identifier}-", suffix=".tmp", dir=CACHE_DIRECTORY, delete=False
        )
        temp_path = Path(temp_file.name)
        temp_file.close()
        command = [
            ffmpeg,
            "-hide_banner",
            "-loglevel", "error",
            "-y",
            "-i", str(path),
            "-ar", "32000",
            "-ac", "1",
            "-af", "volume=2.0,alimiter=limit=0.95,aresample=osf=u8:dither_method=triangular",
            "-f", "u8",
            str(temp_path),
        ]
        try:
            result = subprocess.run(
                command,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                check=False,
            )
            if result.returncode != 0:
                return Response("ffmpeg conversion failed\n", status=500, mimetype="text/plain")
            os.replace(temp_path, cached_pcm)
        except OSError as exc:
            return Response(f"Could not convert audio: {ascii_text(str(exc))}\n", status=500,
                            mimetype="text/plain")
        finally:
            if temp_path.exists():
                temp_path.unlink()

    def paced():
        sent = 0
        start = time.monotonic()
        with open(cached_pcm, "rb") as f:
            while True:
                data = f.read(4096)
                if not data:
                    break
                yield data
                sent += len(data)
                ahead = sent / (PCM_RATE * 1.5) - (time.monotonic() - start)
                if ahead > 0:
                    time.sleep(ahead)

    response = Response(paced(), mimetype="application/octet-stream")
    response.headers["Content-Length"] = str(cached_pcm.stat().st_size)
    response.headers["Cache-Control"] = "no-store"
    response.headers["X-Content-Type-Options"] = "nosniff"
    return response


if __name__ == "__main__":
    app.run(host="0.0.0.0", port=PORT, threaded=True)

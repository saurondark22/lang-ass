"""One-shot Libra worker. Success starts with a format line followed by PCM."""

import json
import os
import re
import resource
import sys
from pathlib import Path


class LimitError(Exception):
    pass


def main():
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))
    os.environ["HF_HUB_OFFLINE"] = "1"
    os.environ["HF_HUB_DISABLE_TELEMETRY"] = "1"

    def offline(event, args):
        if event.startswith("socket."):
            raise PermissionError("Speech runtime is offline")

    sys.addaudithook(offline)
    # Reserve the protocol descriptor before muting native/runtime diagnostics.
    with os.fdopen(os.dup(1), "wb") as result, open(os.devnull, "wb") as quiet:
        os.dup2(quiet.fileno(), 1)
        os.dup2(quiet.fileno(), 2)
        raw = sys.stdin.buffer.read(65537)
        if len(raw) > 65536:
            raise LimitError
        request = json.loads(raw)
        text = request["text"]
        if not isinstance(text, str) or not text.strip() or len(text) > 4000:
            raise LimitError
        folder = Path(request["model"])
        if not folder.is_absolute() or not all(
            (folder / name).is_file()
            for name in (
                "config.json",
                "tokenizer.json",
                "onnx/talker.onnx",
                "onnx/predictor.onnx",
                "onnx/decoder.onnx",
                "frontend/en_acronyms.txt",
                "frontend/en_lexicon.tsv",
                "frontend/zh_rare_tokens.json",
            )
        ):
            return 3

        import numpy as np
        from libra_tts import LibraTTS

        engine = LibraTTS(
            str(folder), backend="onnx", threads=min(os.cpu_count() or 1, 4)
        )
        if engine.sample_rate != 24000:
            return 3
        # Read literal tag words rather than invoking the frontend's events.
        text = re.sub(r"[<>]", " ", text)
        # The frontend normalizes text before encoding; disable event recognition too.
        engine.cfg.tags = []
        generate = engine.backend.generate
        total_frames = 0

        def complete(prompt, seed, max_frames, sampling):
            nonlocal total_frames
            codes = generate(prompt, seed, max_frames, sampling)
            total_frames += len(codes)
            if (
                not len(codes)
                or len(codes) >= max_frames
                or total_frames * engine.backend.up > 7200000
            ):
                raise LimitError
            return codes

        engine.backend.generate = complete
        audio = engine.synthesize(text, voice="nina", lang="en")
        if (
            audio.ndim != 1
            or not audio.size
            or audio.size > 7200000
            or not np.isfinite(audio).all()
        ):
            return 4
        result.write(f"PCM {engine.sample_rate} 1 S16LE\n".encode("ascii"))
        result.write((np.clip(audio, -1, 1) * 32767).astype("<i2").tobytes())
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except LimitError:
        sys.exit(2)
    except Exception:
        sys.exit(4)

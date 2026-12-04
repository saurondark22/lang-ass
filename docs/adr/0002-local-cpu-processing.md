# Local CPU processing

Run inference in app-owned, one-shot CPU workers instead of a separate inference service or the tray process. Use pinned llama.cpp with CoEdIT-small for Proofread and SmolLM2 for Rewrite and Summary Read, plus a private Libra TTS runtime for both audio Prompts; explicit setup downloads keep the tray lightweight and let requests run offline without GPU dependencies. Keep request content in memory, run one stage at a time, and publish model assets only after verifying their pinned or repository-provided size and digest.

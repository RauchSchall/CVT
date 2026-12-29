# Generated artifact cleanup

On 2026-12-01 generated captures and trace payloads were moved out of the
checkout to `/tmp/gb_emu_generated_archive/` so the working tree is small while
the files remain recoverable on this machine. The move covered PNG/BMP frames,
JSON/JSONL/TXT trace payloads, event CSV logs, generated audio/video, raw
snapshots, and captured per-title memory dumps. It did not remove source ROMs,
custom ROM build inputs, survey metadata, summary JSON/Markdown, or the user's
`play_saves/` state.

`bugs/` was a local cache of old fault captures and was moved in full. The
tracked `artifacts/` and `custom_rom/artifacts/` directories retain useful
summaries and metadata. Most `research/evidence/` reports and hash records are
preserved; generated frame and raw trace files were moved. No PNG or JSONL
files remain in the project tree. The two JPG game-menu reference images remain
as documentation. CSV tables in `research/forensic_program/experiments/`
remain as source-analysis data; emulator event CSV traces were moved.

The temporary archive is outside the project and may be cleared by the host.
It is not a new evidence source or a substitute for the retained reports.

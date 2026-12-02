# Артефакты проекта, обмена и экспорта

Статус: **Draft contract**. Поля и предлагаемый .maxstudio-контейнер — проектное предложение, не существующий поддерживаемый формат и не утверждённая схема.

## DATA_ARTIFACTS / Артефакты проекта, обмена и экспорта

MAX / STUDIO · v0.2 DRAFT · 30.11.2026

Артефакты проекта, обмена и экспорта

A / Editable project · .maxstudio

Draft-контейнер: project name/id, tempo/meter, source audio, MIDI, clips/positions/ranges, takes/versions, edits, FX chain, mixer state, recovery metadata. Extension is a proposal, not an existing supported format.

B / Media inventory

Each source has a stable id, relative project path, format, channel count, sample count/duration and integrity reference. Clips reference a source, source in/out and a timeline position. On completion of an overlapping audio recording, each surviving piece keeps its original timeline position and corresponding source offset. The new clip references the newly captured audio. Commit all clip changes for that recording as one undoable edit.

C / Mia request manifest

requestId, project/track/clip/sourceTake IDs, exact start and selected range, source format, tempo/meter, app-FX mode, instruction, source integrity reference. Send only after explicit Send.

D / Mia response manifest

requestId + source reference + new take/version + audio format/duration + alignment/range + processing status. Reject mismatched returns; keep original; accept selects the returned version for the scoped take/range, and Undo restores the previous active version.

E / Export package

Stereo mix: one WAV + selected range/format. Stems: named files with the same start/length, included tracks and declared FX mode. Success is shown only after render and actual save/download complete.

F / Handoff checks

Native Windows vs browser remains an architecture decision. Expose real device capabilities. Spark MINI capture is 44.1 kHz / 16 bit; project processing and export formats are separate.

Официальные технические опоры

Positive Grid: Spark MINI Technical Specifications / Basic Setup Guide. W3C: Media Capture and Streams / Web MIDI API. Технические параметры были проверены в ходе предыдущего аудита.


## Основа первого выпуска

ID проекта, дорожки, клипа, исходника и версии переживают Save/Open. Диапазон содержит позицию на таймлайне, смещение в исходнике, длительность и единицы времени. Этап 06 проверяет версионированную пару request/response локально. Пользовательский обмен подключается после выпуска локальной студии.

## Связанные экраны

Экраны: [D_SAVE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26106) · [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) · [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450) · [S_MIA_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-17216) · [S_MIA_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18400) · [D_STEMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26269) · [D_EXPORT_DONE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26415).

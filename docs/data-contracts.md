# Артефакты проекта, обмена и экспорта

Исторический черновик v0.2 сохранён ниже. Действующие поля локального обмена 0.6.0 и формат проекта описаны в разделе «Реализация этапа 06».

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

## Реализация этапа 06 · MaxStudio 0.6.0

Формат проекта `MAXSTUDIO 5` сохраняет выделенный клип, курсор и конец диапазона, исходный дубль, активную версию и журнал выданных запросов. Версии 1–4 читаются. При первом сохранении в 0.6.0 создаётся манифест версии 5. Для работы в 0.5.3 нужна отдельная копия старого проекта.

| Поле локального JSON v1 | Значение |
|---|---|
| `schema`, `requestId` | Тип и версия документа, UUID конкретного запроса. Новый экспорт того же фрагмента получает новый requestId. |
| `scope.projectId / trackId / clipId` | Идентификаторы владельца фрагмента. Переключение выделения после выдачи запроса сохраняет его адресата. |
| `scope.sourceTakeId / versionId` | Неизменяемый записанный или импортированный исходник и версия, с которой начата обработка. У исходной версии оба UUID совпадают. |
| `scope.timelineStart / sourceOffset / duration` | Начало на таймлайне, начало в декодированном исходнике, число кадров. Отсчёт от нуля, конец исключён. Один кадр содержит отсчёты обоих каналов. `unit=frame`, `timebaseHz=44100` также применяются к импортированным исходникам с другой частотой. |
| `scope.sourceSha256 / versionSha256 / fragmentSha256` | SHA-256 байтов полного исходного файла, файла активной версии и передаваемого WAV. |
| Запрос `maxstudio.mia.request/1` | `audioFile=source.wav` содержит только выбранный сухой фрагмент до фейдов и обработки канала. `sourceFormat` описывает исходный RIFF, `audioFormat` — переданный PCM16, stereo, 44 100 Гц. Записываются инструкция, `appFxMode=dry`, темп и метр проекта. |
| Ответ `maxstudio.mia.response/1` | Повторяет requestId и все обязательные поля scope. Содержит отдельный `newVersionId`, `status=ready`, `audioFile=processed.wav`, объявленный формат и SHA-256 файла. Фактическая длительность и формат должны совпасть с запросом. |

Утилита проверяет журнал, текущий клип, исходный WAV и родительскую версию под блокировкой проекта. Полученные кадры заменяют соответствующий диапазон в копии декодированной родительской версии. Новый WAV получает имя по UUID и сохраняется рядом с проектом. Другие клипы, использующие тот же дубль, продолжают ссылаться на свои версии. Переход активной версии сохраняется атомарно в манифесте. Повтор идентичного ответа возвращает `already applied`, в том числе после Undo. Другой результат для закрытого запроса отклоняется. «Сохранить как» переносит исходники, активные версии и медиа истории обмена.

[Пример запроса, ответа и проверка по отсчётам](reports/06.md)

## Связанные экраны

Экраны: [D_SAVE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26106) · [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) · [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450) · [S_MIA_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-17216) · [S_MIA_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18400) · [D_STEMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26269) · [D_EXPORT_DONE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26415).

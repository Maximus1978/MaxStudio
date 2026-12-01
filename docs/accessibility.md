# Клавиатура, фокус и платформенные состояния

Это исходные требования v0.2 к доступности; реализация и реальный Windows screen reader не проверялись. Документационная доска удаляется из Figma, а UI-экраны остаются.

## UI_STATES / Контролы, фокус и клавиатура

MAX / STUDIO · v0.2 DRAFT · 30.11.2026

Контролы, фокус и клавиатура

Default

Record

Primary

Record

Keyboard focus

Record

Disabled · no valid input

Record

Tab order

Project → Audio settings → Mia → Export → Transport → Add track / edit tools → track headers → selected clip → Editor / Mixer → inspector. No keyboard trap outside modal dialogs.

Space / R / Escape

Space toggles playback; R starts/stops recording when not editing text. Escape closes a dialog or cancels the current gesture; it does not delete audio. Ignore transport shortcuts while a text field has focus.

Arrow keys / Shift / Delete

Arrow keys nudge selected clips/notes; Shift changes step precision. Clip boundaries and note lengths have numeric fields. Delete removes the selection with Undo; destructive project actions require a contextual decision.

Modal behavior

Trap Tab inside the dialog, provide a title and description, focus the first meaningful field, return focus to the opener. Disabled Record includes an explanation and a path to input setup.

1280 × 800

Collapse the right inspector into a drawer. Keep timeline, transport and Editor/Mixer visible. Do not shrink 13px text to fit. Hide secondary tool labels behind a menu when needed.

Открыть компактный экран


## Применение к экранам

Экраны: [S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) · [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [D_INSPECTOR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25734) · [LAPTOP](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181).

См. также UX21–UX24 в [аудите](ux/critical-review.md).

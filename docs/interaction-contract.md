# Контракты взаимодействий

Перенесены без изменения смысла из v0.2. Это целевое поведение; часть прототипных переходов ему противоречит — см. [аудит](ux/critical-review.md).

## C01 · Выбор контекста

Клик по дорожке меняет selectedTrack; клик по клипу меняет selectedClip и нижний Editor. Таймлайн, курсор и loop не сбрасываются. Mixer и FX используют ту же дорожку.

Экраны: [S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) · [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_MIX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13247).

## C02 · Создание ≠ запись

Add track создаёт Audio или Instrument. Create & arm подготавливает вход. Record захватывает данные только на подготовленную дорожку; если входа нет, открывается его настройка.

Экраны: [D_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6068) · [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [S_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) · [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795).

## C03 · Диалоги и отмена

Overlay сохраняет исходный экран. Cancel / Escape закрывает его; focus возвращается на вызвавший контрол. Back внутри мастера меняет только шаг настройки.

Экраны: [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240).

## C04 · Запись и отключение

Stop завершает текущий дубль. При отключении захват останавливается, partial take сохраняется, источник не меняется молча. Следующий Record ждёт доступный вход.

Экраны: [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795) · [D_DISCONNECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6985) · [S_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5028).

## C05 · Audio / MIDI / Instrument

Аудиоустройство получает звук; MIDI-порт получает ноты; виртуальный инструмент озвучивает ноты. Для аппаратного синтезатора USB Audio и MIDI зависят от модели и выбираются отдельно.

Экраны: [D_DEVICES](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6153) · [D_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17181) · [D_INSTRUMENT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17047).

## C06 · Монтаж и история

Move/trim/split/fade хранят недеструктивные edits. Undo/Redo восстанавливает предыдущие значения без перезаписи source. Оба края trim доступны и клавиатурой.

Экраны: [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_SPLIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-7237) · [S_FADE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8043).

## C07 · Mixer и FX

Уровень, pan, mute/solo едины в header/инспекторе/микшере. Перестановка цепочки, bypass и remove обратимы. Входной clipping не лечится playback fader.

Экраны: [S_MIX_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13917) · [S_FX_BYPASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-15202).

## C08 · Мия

Запрос получает выбранный source take + диапазон + позицию + tempo + инструкцию + режим app FX. Возврат — новая версия, выровненная к тому же диапазону. Принятие не удаляет source.

Экраны: [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450) · [S_MIA_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-17216) · [S_MIA_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18400).

## C09 · Сохранение / восстановление

Editable project хранит источники и state. Save failure оставляет сессию открытой. Recovery открывается отдельно и сохраняется новой копией до замены исходного проекта.

Экраны: [D_SAVE_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26487) · [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) · [S_RECOVERED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-20396).

## C10 · Экспорт

Render создаёт listening files. Mix включает track/master processing по выбранному контракту; stems имеют общий start/range, app track FX включены, master processing исключён. Ошибка/отмена не показывает ложный успех.

Экраны: [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [D_STEMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26269) · [D_EXPORT_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26475).


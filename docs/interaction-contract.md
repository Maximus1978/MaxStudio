# Контракты взаимодействий

Актуализированы 2 декабря 2026 после обсуждения подготовки дорожки. Это целевое поведение; часть прототипных переходов ему противоречит — см. [аудит](ux/critical-review.md).

## C01 · Выбор контекста

Один клик по клипу в Arrange выделяет его и соответствующую дорожку. Музыкант может сразу перетащить клип или потянуть за его край. Один клик сохраняет текущий вид нижней панели. Двойной клик открывает редактор выбранного клипа внизу: Drums — шаги паттерна, Keys/Bass — ноты, Audio — редактор аудиоклипа. При открытии сохраняются таймлайн, курсор и loop.

Экраны: [S_EDIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) · [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_MIX](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13247).

## C02 · Создание ≠ запись

Add track начинает подготовку. При создании доступны имя дорожки, тип Audio или Instrument и источник. Музыкант видит и может отредактировать имя до первого дубля. Создание подготавливает дорожку. Отдельное нажатие Record запускает отсчёт или запись. В пустом проекте Record недоступна. Следующий дубль на подготовленной дорожке сразу использует её имя и вход.

Для новой Audio-дорожки студия предлагает последний выбранный аудиовход, если он доступен, в том числе после повторного запуска. Выбор виден и доступен для изменения до создания. Другая дорожка сохраняет назначенный ей вход. Если сохранённый вход недоступен, предложить выбрать доступный вручную. Настройку MIDI-порта и виртуального инструмента хранить отдельно.

Проверка для реализации. Создать «Ритм» со Spark MINI, затем новую Audio-дорожку. Spark предвыбран. Создать «Вокал» с микрофоном. При следующем создании выбран микрофон, а «Ритм» по-прежнему назначен на Spark. После отключения микрофона показать выбор источника.

Экраны: [D_ADD](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6068) · [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [S_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) · [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795).

## C03 · Диалоги и отмена

Overlay сохраняет исходный экран. Cancel / Escape закрывает его; focus возвращается на вызвавший контрол. Back внутри мастера меняет только шаг настройки.

Экраны: [D_AUDIO](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6086) · [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240).

## C04 · Запись и отключение

Stop фиксирует фактический интервал аудиозаписи на подготовленной дорожке. Новый клип занимает весь записанный интервал. У прежних клипов, пересекающих интервал, обрезаются только перекрытые участки. Сохранившиеся части слева и справа остаются самостоятельными клипами на прежних позициях и с правильными смещениями в исходном аудио. Клипы других дорожек сохраняются. Один Undo возвращает весь монтаж в состояние до записи, Redo восстанавливает результат. Начало интервала соответствует началу захвата после отсчёта. Запись в свободном месте просто добавляет клип. Вторую партию, которая должна звучать вместе с первой, записывают через Add track на отдельную дорожку. При отключении захват останавливается, partial take сохраняется, источник не меняется молча. Следующий Record ждёт доступный вход.

Экраны: [S_REC](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4795) · [D_DISCONNECT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6985) · [S_TAKE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-5028).

## C05 · Audio / MIDI / Instrument

Аудиоустройство получает звук; MIDI-порт получает ноты; виртуальный инструмент озвучивает ноты. Для аппаратного синтезатора USB Audio и MIDI зависят от модели и выбираются отдельно.

Экраны: [D_DEVICES](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-6153) · [D_MIDI](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17181) · [D_INSTRUMENT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-17047).

Повторная запись MIDI для ударных и клавишных по умолчанию использует режим «Добавить ноты». Stop сохраняет сыгранные события вместе с уже существовавшими. Явный выбор «Заменить ноты» до записи замещает материал записанного диапазона на выбранной дорожке. Вне диапазона партия сохраняется. Undo возвращает состояние до прохода. Поведение длинных нот на границе требует спецификации в этапе 04.

## C06 · Монтаж и история

Move/trim/split/fade хранят недеструктивные edits. Undo/Redo восстанавливает предыдущие значения без перезаписи source. Оба края trim доступны и клавиатурой. Удаление, дублирование, буфер клипов, множественное выделение и переназначение дорожки описаны в [03A](clip-editing-03a.md).

Экраны: [S_TRIM](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-6534) · [S_SPLIT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-7237) · [S_FADE](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-8043).

## C07 · Mixer и FX

Mixer открывается в нижней панели. Таймлайн остаётся виден. При открытии Mixer и возврате к монтажу сохраняются проект, выбранные дорожка и клип, курсор и масштаб.

Уровень, pan, mute/solo едины в header/инспекторе/микшере. Перестановка цепочки, bypass и remove обратимы. Входной clipping не лечится playback fader.

Экраны: [S_MIX_EDITED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-13917) · [S_FX_BYPASS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-15202).

## C08 · Мия

Запрос получает выбранный source take + диапазон + позицию + tempo + инструкцию + режим app FX. Возврат — новая версия, выровненная к тому же диапазону. Прослушивание A/B сравнивает исходник и обработанный вариант на той же позиции и в том же диапазоне. «Использовать версию» делает выбранный вариант активным. Исходник остаётся доступен. Если оставить оригинал, на таймлайне продолжает звучать оригинал.

Экраны: [S_MIA](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-15450) · [S_MIA_READY](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-17216) · [S_MIA_APPLIED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-18400).

## C09 · Сохранение / восстановление

Editable project хранит источники и state. Save failure оставляет сессию открытой. Recovery открывается отдельно и сохраняется новой копией до замены исходного проекта.

Экраны: [D_SAVE_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26487) · [D_RECOVER](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26151) · [S_RECOVERED](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-20396).

## C10 · Экспорт

Render создаёт listening files. Mix включает track/master processing по выбранному контракту; stems имеют общий start/range, app track FX включены, master processing исключён. Ошибка/отмена не показывает ложный успех.

Экраны: [D_EXPORT](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26240) · [D_STEMS](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26269) · [D_EXPORT_ERROR](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=29-26475).


## C11 · Доступность команд и правая панель

Постоянные команды, которые временно недоступны, сохраняют место и выглядят выключенными. До появления клипа контекстные операции монтажа скрыты. Команда с недоступной кнопкой также недоступна с клавиатуры. Для узнаваемых команд транспорта использовать привычные иконки, доступное имя и подсказку при наведении и фокусе. Названия специализированных операций и источников оставлять видимыми.

Свойства дорожки по умолчанию свёрнуты. Постоянная кнопка с пиктограммой правой панели переключает её, сохраняя дорожку, клип, позицию и масштаб. Таймлайн занимает освободившуюся ширину. Явное открытие Мии показывает её панель. В компактной версии инспектор открывается поверх рабочего пространства. Имя дорожки, источник при подготовке, Record, Stop и статус записи доступны при закрытом инспекторе.

[Пустой проект](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4463) · [Подготовленная дорожка](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) · [Редактор](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=28-5831) · [Ноутбук](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181)

## C12 · Кнопки Studio и компоновка шапки

Play, Stop, Record, Undo и Redo в транспорте и панели редактирования представлены стандартными символами: треугольником, квадратом, красным кругом и двумя изогнутыми стрелками. Короткая подсказка сообщает название команды. В пустом проекте подсказка у Record объясняет, что сначала требуется создать дорожку. Add track, Import audio и выбор источника имеют видимую текстовую подпись. Более точные команды в диалогах сохраняют формулировку результата.

В приложении клавиатурный фокус показывает ту же подсказку, что наведение. Средствам чтения с экрана доступны название, состояние кнопки и её назначение.

**Требование к реализации шапки.** Правая группа (Audio settings, Mia, Export, Scenarios, переключатель правой панели — в тех режимах, где эти кнопки предусмотрены) выровнена по правому внутреннему краю шапки. Свободное место находится между сведениями о проекте и группой. Расстояния между соседними кнопками и правый внутренний отступ сохраняются при изменении ширины окна. Проверка на 1440 и 1280 px: крайняя кнопка остаётся у правого отступа, название проекта и статус не перекрывают действия. При нехватке места первым сокращается отображаемое название проекта. Scenarios остаётся элементом просмотра прототипа. Требование по выравниванию описано для разработки, текущая шапка Figma сохраняет прежнюю компоновку.

[Подготовленная дорожка](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=26-4533) · [Ноутбук](https://www.figma.com/design/t8UIOTrzvHgWjkA2OoYVNJ/Max-Studio?node-id=30-25181)

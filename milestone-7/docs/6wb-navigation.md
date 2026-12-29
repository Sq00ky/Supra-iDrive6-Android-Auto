# 6WB navigation and HUD

Select **Settings → Cluster & HUD → HUD profiles → 6WB** and enable turn arrows in Cluster & HUD.
The profile adds **Scroll long street names** (on by default) and **6WB windscreen HUD**.
Automatic uses the coded chassis prefix. F30/F31 share MOST `82/00` with the cluster and use the measured
126×77 surface for projection. F10/F11 use a separate `82/02` terminal. An unknown chassis defaults to
cluster only. Select the layout manually if needed. Off keeps cluster guidance.

| MOST 82/00 | Size / capacity | Android Auto | Назначение |
|---|---|---|---|
| 0x18/19 | 305×44 | Road shield, 62×26 | Щиток дороги |
| 0x1A | 255 UTF-16 | Native street text | Улица манёвра |
| 0x1B / 0x1C | 5 / 3 UTF-16 | Distance / unit | Расстояние и единицы |
| 0x1D/1E | 145×44 | Following maneuver | Следующая стрелка |
| 0x1F/20 | 221×158 | Current maneuver | Основной манёвр |
| 0x23/24 | 283×40 | Lane guidance | Подсказки по полосам |
| 0x35 | 0–255 | Approach within 500 m | Шкала приближения |

The first step in AA `0x8006` supplies the maneuver, street and lanes. A second step adds a small arrow.
A new single-step message hides it. Position updates (`0x8007`) retain it. An unnamed street clears the text.
The street window estimates glyph widths and advances every 0.5 s after a 1.5 s pause. Recognized route numbers
move to a separate shield. Set `NBT_ROAD_COUNTRY` to RU, US, DE, IT, NO, SE, PL or ZA to disambiguate national routes.
Polish DK and DW roads are recognized without it; A and S roads need `NBT_ROAD_COUNTRY=PL`.
South African N, R and M routes need `NBT_ROAD_COUNTRY=ZA` (rounded rectangles: blue for N routes, green for R and M routes, Google Maps-style colours).
If the cluster refuses a bitmap, the number stays in the text. Factory guidance takes priority.

## Настройка

Откройте **Settings → Cluster & HUD → HUD profiles → 6WB** и включите стрелки в разделе Cluster & HUD.
Прокрутка **Scroll long street names** включена по умолчанию. В меню **6WB windscreen HUD** можно выбрать
автоопределение кузова, F30/F31 с общим терминалом `82/00`, F10/F11 с отдельным `82/02` или Off для вывода
только на приборку. Если автоматический режим не распознал кузов, выберите вариант вручную.

Первый шаг `0x8006` задаёт манёвр, улицу и полосы. Второй шаг добавляет маленькую стрелку.
Она исчезает, когда в новом сообщении нет второго шага. Обновление расстояния `0x8007` сохраняет стрелку.
Пустая улица очищает поле. Ширина строки рассчитывается по оценке ширины букв. После паузы 1,5 с
длинная строка сдвигается каждые 0,5 с. Номер дороги выводится слева отдельно. При отказе приборки
принять щиток номер остаётся в тексте. Для неоднозначных номеров можно задать `NBT_ROAD_COUNTRY`
(RU, US, DE, IT, NO, SE, PL). Польские DK и DW распознаются и без него, а для A и S нужен
`NBT_ROAD_COUNTRY=PL`. Для южноафриканских трасс нужен `NBT_ROAD_COUNTRY=ZA`. При запуске штатного ведения
Android Auto уступает приборку.

[Манёвры / Maneuvers](6wb-new-style-maneuvers-preview.png) ·
[Полосы / Lanes](6wb-new-style-lanes-preview.png) ·
[HUD](6wb-windscreen-hud-preview.png) ·
[South African road shields](za-road-shields-preview.png)

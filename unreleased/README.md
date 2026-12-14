# Unreleased one-off fixes / Неопубликованные разовые исправления

**EN.** Fixes the author made for problems in their own playthrough. Sources only: no releases, no packages, no
support. They are tied to one game setup (Zliden Mod Pack / TotalRebalance, ARP) and may do nothing or harm elsewhere.

**RU.** Исправления, которые автор делал под проблемы своего прохождения. Только исходники: без релизов, пакетов и
поддержки. Привязаны к одной сборке (Zliden Mod Pack / TotalRebalance, ARP) и в другой могут ничего не дать или навредить.

| Мод | Что делает | Судьба |
|---|---|---|
| [MemReserve](MemReserve) | держит 96 МБ адресного пространства и отдаёт их, когда SharedBase не может выделить память (вылет при загрузке сохранения) | установлен у автора |
| [LagoSlavesFix](LagoSlavesFix) | квест «Рабы для Лаго» (`Sancho_Slaves`): ставит событие `Emaciated_Ready` и снимает в памяти условие «раб рядом с FP_Lago_Stollen» | квест сдан, мод снят |
| [KnightFactionFix](KnightFactionFix) | рыцарь `Knight_Erant_Nordmar` (ARP) с фракцией Citizen дрался с огром Гробоком: раз в 2 с ставит ему фракцию Nordmar | проверен, снят |

Сборка: `tools\get-sdk.ps1`, затем `cmake -S unreleased\MemReserve -B unreleased\MemReserve\build -A Win32`
(для LagoSlavesFix и KnightFactionFix — папка `mod`).

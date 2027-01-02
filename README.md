<p align="center">
  <img src="branding/logo/vergos-lockup.svg" alt="VERGOS" width="420">
</p>

<p align="center"><strong>Настольная система, в которой привычные дела делаются сразу.</strong></p>

# VERGOS

VERGOS — свободная настольная система на Debian 13 и KDE Plasma 6. Русский язык включён по умолчанию. Образ собирается на своей машине командой `./build-iso.sh`.

VERGOS is a fork of Wild OS, with thanks to the upstream project.

## Привычно как в Windows

Пуск, панель задач и окна устроены так, чтобы человек за компьютером сразу нашёл файлы, параметры и нужную программу.

![Рабочий стол](docs/screenshots/desktop.png)

## Для работы

Документы, Таблицы и Презентации открывают файлы Word, Excel и PowerPoint. Остальные части LibreOffice можно добавить в мастере первого запуска.

![Параметры](docs/screenshots/settings.png)

## Для игр

Steam можно поставить и пользоваться им как раньше. Мастер первого запуска проверяет видеокарту и предлагает драйвер для этого компьютера.

![Мастер первого запуска](docs/screenshots/wizard.png)

## Программы Windows и Android двойным щелчком

Файл `.exe` или `.msi` открывается через Wine. Файл `.apk` ставится как приложение Android: если поддержка ещё выключена, система предложит включить её и скачать образ.

![Установка EXE](docs/screenshots/exe-install.png)

![Установка APK](docs/screenshots/apk-install.png)

## Защита с первого запуска

В основе стоят пакеты усиления Kicksecure: укреплённое ядро, AppArmor, контроль новых USB-устройств и подписанные обновления из репозитория VERGOS.

![Магазин](docs/screenshots/store.png)

## Телефон

Телефон Samsung или другой Android связывается с компьютером приложением VERGOS Link. На странице «Телефон» в Параметрах выбирают «Связать устройство», на телефоне подтверждают тот же код. Сеть компьютера должна быть отмечена как домашняя.

## Бесплатно

VERGOS можно свободно использовать, изучать и изменять. Код распространяется по лицензии GPL-3.0-or-later.

## English

VERGOS is a free desktop based on Debian 13 and KDE Plasma 6. It opens `.exe` and `.msi` files with Wine, can run Android apps through Waydroid, uses Rusty Files, and starts a first-run wizard that checks drivers for the computer in front of you. Russian is the default language. Updates come from VERGOS's own package repository.

## Системные требования

- 64-разрядный процессор
- 4 ГБ памяти, лучше 8 ГБ
- 25 ГБ на диске
- Для программ Windows через Wine отдельная лицензия Windows не нужна

## Скачать

Готовый образ публикуется в [выпусках GitHub](https://github.com/nterra557/verg-os/releases/tag/v0.2). Рядом с образом лежит файл контрольной суммы.

## Установка

1. Запишите ISO на флешку объёмом от 8 ГБ.
2. Загрузитесь с неё и выберите установку VERGOS.
3. После первого входа пройдите мастер: драйверы, программы и браузер.

## Сборка

Полный ISO собирается в Docker:

```sh
git clone https://github.com/nterra557/verg-os.git
cd verg-os
git checkout cursor/vergos-0.2-fixes-2e28
./build-iso.sh
```

Образ появится в `out/`. Подробности: [docs/BUILDING-VERGOS.md](docs/BUILDING-VERGOS.md). Заметки выпуска: [docs/RELEASE-NOTES-0.2.md](docs/RELEASE-NOTES-0.2.md).

Приложение для телефона собирается отдельно, см. [android/vergos-link/BUILDING.md](android/vergos-link/BUILDING.md).

## Скриншоты

Заглушки лежат в [docs/screenshots](docs/screenshots). Настоящие снимки можно положить туда же под теми же именами.

## Лицензия

GPL-3.0-or-later. Текст лицензии: [LICENSE](LICENSE).

# VERGOS 0.2

## Русский

VERGOS 0.2 собирается поверх ветки 0.1. Образ по-прежнему строится командой `./build-iso.sh`.

- В образ снова входит `wine32`, поэтому настройка программ Windows может завершиться.
- Мастер первого запуска проверяет видеокарту, Wi-Fi, Bluetooth и принтеры, затем предлагает LibreOffice, мультимедиа, Chrome и Opera.
- Brave больше не ставится вместе с системой. Steam остаётся доступен как раньше.
- Двойной щелчок по APK предлагает включить приложения Android, скачивает образ и только потом ставит файл. При отмене APK не устанавливается.
- Файлы `.exe` и `.msi` открываются через Wine. Связи типов файлов проверены в образе и в Rusty Files.
- Собственный LibreOffice 26.8.3 закреплён, чтобы обновление из Debian Backports не удаляло Документы, Таблицы и Презентации. Окно обновлений объясняет, почему такое обновление отложено.
- На панели задач по умолчанию виден индикатор раскладки клавиатуры.
- Русский язык используется по умолчанию. Уведомление о настройке режима Windows переведено.
- Улучшена читаемость подписей, баннеров Магазина и блока отложенных обновлений.
- Плитка Android в быстрых параметрах стоит среди основных плиток.
- Для телефона есть приложение VERGOS Link. На домашней сети открыты порты TCP и UDP 1714–1764.

## English

VERGOS 0.2 builds on the 0.1 integration branch. The image is still built with `./build-iso.sh`.

- `wine32` is installed again, so Windows program setup can finish.
- The first-run wizard checks the graphics card, Wi-Fi, Bluetooth and printers, then offers LibreOffice, multimedia, Chrome and Opera.
- Brave is no longer installed with the system. Steam stays available as before.
- Double-clicking an APK offers to turn on Android apps, downloads the image, and only then installs the file. Cancelling leaves the APK uninstalled.
- `.exe` and `.msi` files open with Wine. The file-type associations were checked in the image and in Rusty Files.
- VERGOS LibreOffice 26.8.3 is pinned so a Debian Backports update cannot remove Write, Tables and Slides. The updates window explains why that update is held back.
- The keyboard layout indicator is shown on the panel by default.
- Russian is the default language. The Windows mode setup notification is translated.
- Captions, Store banners and the held-updates block are easier to read.
- The Android tile sits with the main quick-settings tiles.
- Phones use the VERGOS Link app. Home networks open TCP and UDP ports 1714–1764.

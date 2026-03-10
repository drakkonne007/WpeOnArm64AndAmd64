# WpeOnArm64AndAmd64
Небольшой пример рабочего приложения в нативной zero-copy отрисовки с WPEWebKit и Wayland

Первым делом надо скачать несколько библиотек:
•	wpewebkit-2.50.4 (https://wpewebkit.org/release/wpewebkit-2.50.4.html)
•	WPEBackend-fdo (https://github.com/Igalia/WPEBackend-fdo)
•	libwpe (https://github.com/WebPlatformForEmbedded/libwpe)
•	libbacktrace (https://github.com/ianlancetaylor/libbacktrace)
Я использовал именно эти версии, они были последними на момент конца 2025 года. Потом, нам конечно надо все эти библиотеки скомпилировать. Начинаем НЕ с WpeWebKit. Потому что она нуждается в других репозиториях. Компилируем остальные указанные библиотеки прямо на RPi5 (или кросс компилятором, я делал прямо на RPi5 для уверенности). После компиляции этих трёх библиотек мы начинаем компилировать WpeWebKit. Вы столкнётесь с тем, что оно напишет ошибки в нехватке библиотек. Ни в коем случае не отключайте их флагами – просто скачивайте все нужные библиотеки с github и компилируйте их, устанавливая, и заново запуская сборку WpeWebKit. Таких библиотеки будет много, но они все маленькие (libwoff, libavif и др). После того, как ошибок не будет – запускайте сборку wpewebkit-2.50.4 с параметрами -j1. Почему так – WpeWebkit очень большая библиотека – и собирается примерно СУТКИ. Это не шутка. Если вы запустите её на все ядра – RPi5 не хватит ресурсов и сборка упадёт. Я запускал сборку в один поток на ночь и шёл домой. Советую воспользоваться xterm для запуска sudo ninja -j1 по ssh, чтобы после отключения от ssh у вас RPi5 продолжала компилировать.
После успешной компиляции эту библиотеку надо установить. Собственно – на этом кончается самый основной этап – у нас есть среда выполнения WpeWebKit кода.

Статья: Кросс-компиляция WPE WebKit для Raspberry Pi 5 с поддержкой EGLImage (Zero-Copy) и фоллбэком на SHM для WSL.

1. Как перетащить нужные библиотеки с Raspberry Pi на локальную машину
Для кросс-компиляции необходимо создать актуальный sysroot. Сделать это можно, скопировав библиотеки с работающей малины.
На рабочем компьютере, в папке вашего проекта (например, в vendor/rpi/root_fs), воспользуйтесь rsync, чтобы вытянуть данные:

rsync -av --mkpath --no-perms user@rpi_ip:/usr/include ./root_fs/usr/
rsync -av --mkpath --no-perms user@rpi_ip:/usr/local/include ./root_fs/usr/local/
rsync -av --mkpath --no-perms user@rpi_ip:/usr/lib ./root_fs/usr/
rsync -av --mkpath --no-perms user@rpi_ip:/usr/share ./root_fs/usr/
rsync -av --mkpath --no-perms user@rpi_ip:/lib ./root_fs/

ПРИМЕЧАНИЕ: Если какие-то библиотеки или WPE были установлены руками (например, в /usr/local/lib), их также нужно стянуть.

Второй критический шаг — исправление абсолютных ссылок. Внутри sysroot многие библиотеки (например, libm.so) ссылаются на `/lib/...` или `/usr/lib/...`. При попытке сборки на хосте, линкер попытается найти эти файлы в ВАШЕЙ ОС (x86_64), что приведет к ошибке `cannot open .../libm.so: No such file or directory`.

Для исправления воспользуйтесь скриптом:
```bash
# В папке проекта
./scripts/fix_sysroot_links.sh ./vendor/rpi/root_fs
```
Этот скрипт сконвертирует все абсолютные symlinks в относительные.

2. Установка кросс-компилятора и сборка под ARM64
Команды rsync на предыдущем шаге скопировали только заголовочные файлы и собранные библиотеки (sysroot), чтобы линкер мог правильно связать ваш код с библиотеками Raspberry. Сам кросс-компилятор (который работает на x86_64 вашей рабочей машины, а собирает под ARM64) не скачивается с RPi5 — его нужно установить на ваш рабочий ПК.

Для Ubuntu / WSL (Debian):
```bash
sudo apt update
sudo apt install gcc-aarch64-linux-gnu g++-aarch64-linux-gnu
```

После этого CMake нужно направить на ваш root_fs. Для этого прописываются CMAKE_SYSROOT и устанавливаются правильные пути для pkg-config через переменные среды.

Пример сборки:
```sh
# Задаем окружение pkg-config перед CMake:
export PKG_CONFIG_SYSROOT_DIR="/абсолютный/путь/до/root_fs"
export PKG_CONFIG_LIBDIR="$PKG_CONFIG_SYSROOT_DIR/usr/local/lib/pkgconfig:$PKG_CONFIG_SYSROOT_DIR/usr/lib/aarch64-linux-gnu/pkgconfig:$PKG_CONFIG_SYSROOT_DIR/usr/share/pkgconfig"
unset PKG_CONFIG_PATH

mkdir build && cd build
cmake .. -DCMAKE_TOOLCHAIN_FILE=../cmake/rpi5_toolchain.cmake -DCMAKE_SYSROOT=/абсолютный/путь/до/root_fs
make
```
Это соберет исполняемый файл под ARM64, готовый к переносу и запуску на Raspberry Pi 5.

3. Структура примера: GPU Zero-Copy и фоллбэк на SHM (WSL)
В данном репозитории-примере приведен файл src/simple_window_gl.cpp. 
Он демонстрирует как запустить WPE WebKit backend так, чтобы на целевом устройстве (Малина) работал GPU Zero-Copy через EGLImageKHR, а на WSL, где аппаратное EGLImage может не работать - срабатывал программный SHM.

Обратите внимание на инициализацию `exportable_client` (struct wpe_view_backend_exportable_fdo_egl_client):
```cpp
static struct wpe_view_backend_exportable_fdo_egl_client exportable_client = {
    .export_egl_image = nullptr,
    .export_fdo_egl_image = on_export_fdo_egl_image,
    .export_shm_buffer = on_export_shm_buffer,
};
```
- GPU Zero-Copy: При наличии GPU вызывается `on_export_fdo_egl_image`. В нем полученный EGLImage биндится напрямую в OpenGL текстуру через расширение `OES_EGL_image`. Это работает максимально быстро (Zero-Copy).
- Фоллбэк на SHM (для WSL): Если аппаратное ускорение недоступно, вызывается `on_export_shm_buffer`. В примере реализован корректный перенос данных из SHM-буфера в текстуру с учетом `stride` (через `GL_UNPACK_ROW_LENGTH`), что гарантирует работу приложения даже там, где нет EGLImage.
4. Запуск и отладка
Для удобства тестирования в репозитории подготовлен универсальный скрипт `run.sh`. Он автоматически настраивает окружение, запускает композитор Weston с черным фоном и само приложение через механизм `autolaunch`.

Для запуска выполните (желательно через `sudo` для прямого доступа к DRM/TTY):
```bash
sudo ./run.sh 1920 1080 index.html
```

Скрипт сам:
- Создаст временный `weston.ini`.
- Настроит `XDG_RUNTIME_DIR`.
- Найдет путь к библиотекам WPE.
- Запустит Weston с вашим приложением "поверх".

Это позволяет запускать примеры "одной кнопкой" сразу после загрузки системы в консоль.

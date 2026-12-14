# MCOimg Windows Shell Extension

Миниатюры и предпросмотр MCOimg **v3/v4** для Windows 10/11 x64.
Версия расширения — **1.0.0**. Форматы v0/v1/v2 не поддерживаются.

## Готовый комплект

Распространяйте каталог `package/` целиком. Получателю не нужны CMake, MSVC,
Flutter или исходники приложения. Нужен Windows PowerShell 5.1. Inter встроен
в DLL; для эмодзи используются системные шрифты Windows.

В терминале администратора внутри распакованного пакета:

```powershell
.\install.bat
if ($LASTEXITCODE -ne 0) { throw 'Installation failed' }
```

Та же команда обновляет установленную версию. `status.bat` показывает состояние,
`uninstall.bat` снимает регистрацию и удаляет все номерные версии.
Режимы установки, перезапуск Explorer/prevhost, уборка и ошибки описаны в
[deployment.md](docs/deployment.md).

## Подготовка к сборке

Нужны CMake, MSVC с Windows SDK и Windows PowerShell 5.1. Библиотека выполнения
MSVC подключена статически. Flutter и репозиторий приложения не нужны: таблицы,
шрифт и эталоны уже включены в проект.

### CMake в PATH

Если CMake уже доступен, пропустите этот блок. Иначе укажите каталог установленного
CMake в `$cmakeBin` и выполните команды. Ниже — путь к CMake из Visual Studio Tools.
Блок не устанавливает CMake: он добавляет имеющийся инструмент в PATH текущего
окна и пользователя для новых окон. Права администратора для этого не нужны.

```powershell
$cmakeBin = 'D:\Program Files\VisualStudioTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin'
if (-not (Test-Path -LiteralPath "$cmakeBin\cmake.exe" -PathType Leaf)) {
    throw 'CMake не найден по этому пути'
}

# PATH текущего окна PowerShell
if ($cmakeBin -notin ($env:Path -split ';')) { $env:Path = "$cmakeBin;$env:Path" }

# Пользовательский PATH для новых окон
$userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
if ($cmakeBin -notin ($userPath -split ';')) {
    [Environment]::SetEnvironmentVariable('Path', "$cmakeBin;$userPath", 'User')
}
cmake --version
ctest --version
```

Если проверка пути не проходит, найдите установленный `cmake.exe` либо добавьте
компонент CMake через установщик Visual Studio. Затем повторите блок с верным
путём. Обе команды `--version` должны выводить версии инструментов.

## Компиляция, тесты и упаковка

Готовый блок из корня проекта. Для проверки сборки с нуля сначала удалите `build`.

```powershell
cd V:\_temporary-git\MCOimg-Windows-shell-extension
Get-Command cmake,ctest -ErrorAction Stop | Out-Null

# Конфигурация новой сборки
cmake -S . -B build -A x64
if ($LASTEXITCODE -ne 0) { throw 'Configuration failed' }

# Компиляция DLL и тестов из исходников
cmake --build build --config Release
if ($LASTEXITCODE -ne 0) { throw 'Build failed' }

# Все проверки
ctest --test-dir build -C Release --output-on-failure
if ($LASTEXITCODE -ne 0) { throw 'Tests failed' }

# Готовый комплект для распространения
cmake --install build --config Release --prefix package
if ($LASTEXITCODE -ne 0) { throw 'Packaging failed' }
```

Результат — `package/MCOimgShell.dll` и сопровождающие файлы. `cmake --install`
только наполняет каталог пакета; регистрацию выполняет отдельный `install.bat`.
Перед выпуском изменённой DLL повысьте VERSION в `CMakeLists.txt`: другую DLL с
уже установленным номером установщик отклоняет. Если изменились только скрипты
или документация, проверьте соответствующие скрипты и повторите упаковку.
Пересборка DLL для таких изменений не нужна.

## Что можно удалить перед сборкой

- `build/` — удалите для полной сборки с нуля; CMake создаст его заново.
- `build-before-move/` — прежняя сборка со старыми путями; больше не нужна.
- `package/` — можно удалить, если старый готовый комплект не нужен; упаковка создаст новый.
- `docs/archive/` — необязательная история разработки; сборка, тесты и установка её не используют.

Сохраните `src`, `assets`, `tests`, `third_party`, `installer`, `tools`, актуальные
руководства и корневые файлы проекта. Замороженные таблицы в `src` и эталоны
в `tests/fixtures` — рабочие входные данные. Их не удаляют и не перегенерируют
перед обычной сборкой; к архивным заметкам они не относятся.

## Документы исходного проекта

- [deployment.md](docs/deployment.md) — установка, обновление, статус, удаление и диагностика готового пакета.
- [reference-integration.md](docs/reference-integration.md) — работа с Dart-экспортёрами и эталонами, отдельно от обычной сборки.
- [architecture.md](docs/architecture.md) — устройство декодера и рендерера, ограничения совместимости.
- [archive/README.md](docs/archive/README.md) — назначение исторических заметок; это не текущая инструкция.

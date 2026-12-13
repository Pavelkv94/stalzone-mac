# STALZONE на Mac с Apple Silicon

[English version](README.md)

Скрипты и патчи, чтобы играть в **STALZONE** (бывший STALCRAFT от EXBO) на Mac с процессором Apple
Silicon. Используются только открытые компоненты: Wine, Mesa (Zink) и KosmicKrisp (Vulkan поверх Metal).

Это проект энтузиаста. Он не связан с EXBO, CodeWeavers, Epic Games и Apple и не одобрен ими.
Игра, лаунчер и античит **не изменяются, и их проверки не обходятся**. Скрипты только готовят
Windows-среду вокруг них. В свой аккаунт ты входишь сам.

## Что работает

| Что | Состояние |
|---|---|
| Лаунчер EXBO (вход, загрузка, обновления) | ✅ работает |
| Античит EXENS | ✅ работает |
| Классический клиент (OpenGL) | ✅ играть можно: около 35–40 FPS на средних настройках (MacBook Air M5) |
| Новый клиент (DX12 / Vulkan) | ❌ не запускается: Easy Anti-Cheat отказывается работать под Wine на macOS. Изменить это могут только EXBO и Epic |

Проверено на одном компьютере: MacBook Air M5, 24 ГБ, macOS 27.0.1, регион RU (stalzone.net).
Другие Mac и версии macOS не проверялись. Будем рады отчётам.

Известные проблемы:
- Примерно раз в 10 секунд FPS ненадолго проседает, а при подгрузке мира бывают паузы. Обе
  проблемы связаны с тем, что Java-код игры работает через Rosetta 2. Подробности отправлены в EXBO.
- Новые объекты могут появляться с небольшой задержкой: шейдеры собираются в фоне, а не
  останавливают кадр.
- Плавнее всего игра идёт на средних настройках с ограничением около 45 FPS.

## Что нужно

- Mac с Apple Silicon и macOS 26 или новее (графическому драйверу нужен Metal 4)
- Rosetta 2: `softwareupdate --install-rosetta`
- Около 60 ГБ свободного места (сама игра занимает около 50 ГБ)

## Установка

```bash
git clone https://github.com/Pavelkv94/stalzone-mac.git
cd stalzone-mac
./stalzone install
```

`install` скачивает наши готовые сборки со страницы [Releases](../../releases) и проверяет их SHA-256.
Если ты собрал их сам ([docs/BUILD.md](docs/BUILD.md)): `./stalzone install --artifacts dist/stalzone-mac-artifacts-<версия>.tar.gz`.

Команда `install` делает всё в папке `~/Games/stalzone-mac` (другую папку можно задать через `STALZONE_HOME=...`):
1. Скачивает обёртку [Sikarugir](https://github.com/Sikarugir-App) и её движок Wine, собранный из
   открытого кода CrossOver 24.0.7 от CodeWeavers, и проверяет их SHA-256.
2. Скачивает и ставит наши сборки: два исправленных файла Wine, Mesa для Windows (OpenGL поверх Vulkan) и
   Vulkan-драйвер KosmicKrisp.
3. Создаёт префикс Wine и записывает в его реестр настройки графики.
4. Скачивает официальный установщик EXBO с stalzone.net и запускает его. Заверши установку в его окне.

## Как играть

```bash
./stalzone play
```

В лаунчере выбери **Играть → OpenGL**. Когда игра запустится, можно выполнить
`./stalzone close-launcher`: это освободит около 40% одного ядра процессора, а игра и античит
продолжат работать.

Другие команды: `./stalzone stop`, `./stalzone doctor`, `./stalzone help`.

## Как это устроено

```
stalzone.exe (Java, OpenGL 3.3)
  → Mesa 26.3.1 WGL + Zink (OpenGL поверх Vulkan), DLL Windows в префиксе, только для игры
  → winevulkan → KosmicKrisp (Vulkan 1.4 поверх Metal), сборка x86_64 из форка phorus-group/mesa
  → Metal → видеокарта Apple
Wine: движок Sikarugir CX 24.0.7 + наши winemac.so и kernelbase.dll; x86-код выполняется через Rosetta 2
```

Что исправляют наши патчи:
- `patches/wine/0003`: окно лаунчера EXBO не появлялось (layered-окна не показывались).
- `patches/wine/0004`: игра падала с ошибкой «entry point free could not be located in api-ms-win-crt-heap».
- `patches/kosmickrisp` (вариант «flow»): артефакты геометрии (точная математика вершин), вылет при
  переполнении таблицы запросов видимости и несколько улучшений производительности.
- `patches/mesa/0007`: шейдеры собираются в фоне и не останавливают кадр.

### О приватности

Лаунчер EXBO записывает в свой лог все переменные окружения процесса. Если бы Wine унаследовал
окружение терминала, ключи API и токены, которые там есть, попали бы в этот лог. Поэтому все
команды Wine идут через `lib/winec`: он запускает Wine с минимальным чистым окружением.

## Лицензия

Наши скрипты распространяются по лицензии MIT ([LICENSE](LICENSE)). Патчи к Wine — по лицензии Wine
LGPL-2.1-or-later, патчи к Mesa — по лицензиям Mesa. Подробнее: [THIRD-PARTY.md](THIRD-PARTY.md).
STALZONE, STALCRAFT и EXBO — товарные знаки их владельцев.

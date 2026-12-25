HULK PC 2008 / DXVK — Native Resource + HLSL Shader Bridge (Win32 x86)

Состав:
  dinput8.dll — только системный DirectInput8Create + загрузка наших двух ASI
  HulkBridge.asi — перенаправление index.ind и согласованных PC-совместимых ARC-наборов
  HulkShader.asi — точечная HLSL/SM3-компиляция взамен оригинального PC VS/PS
  tools/build_hulk_pc_bridge.py — отдельный PC-совместимый index/ARC со всеми каталогами
  tools/map_pc_d3d9_shaders.py — карта оригинальных 196 D3D9 шейдеров по хешу

1. Install.cmd — выбираешь папку оригинальной игры с HULK.EXE.
2. Инсталлятор проверяет SHA256 HULK.EXE, делает резервные копии и
   НЕ МЕНЯЕТ оригинальные .ARC, index.ind, сохранения и DXVK d3d9.dll.
3. В HulkBridge.ini изначально все изменения ВЫКЛЮЧЕНЫ.
4. Подстановку ресурсов включать только после создания согласованного sidecar-пакета
   HulkBridge/index.ind и соответствующих ARC. Для категории 4 обязательны все
   три физических группы: HAVOKS.ARC, HAVOKMOP.ARC и SKELETON.ARC; они должны
   сохранять исходные PC-записи и добавлять только проверенные PC-совместимые
   payloads. Категория 4 предоставляет ресурсы, но сама по себе не подключает
   QuickData-графы, Havok object lifecycle или модельные привязки разрушений.
   Упаковщик сохраняет внешний index.ind и внутренние каталоги ARC.
5. Установка Xbox 360 .ARC или перекодированного Xbox index.ind ЗАПРЕЩЕНА:
   индексы не конвертируют вершинный формат и GPU Xenos шейдеры.
6. При наличии PC HLSL 3.0 для конкретной программы путь формируется по
   оригинальному FNV32 + CRC32 + длине байткода. HulkShader.asi компилирует
   HLSL на ходу через Windows D3DCompiler_47, ошибки возвращают PC shader.
   Имена файлов VS_FNV_CRC_LENGTH.hlsl из original_pc_shader_map_metadata.json.
   Это НЕ автоматическая трансляция Xbox Xenos в PC D3D9.
7. Внешний HulkPC.asi (наша старая версия) НЕ ЗАГРУЖАЕТСЯ новым proxy,
   чтобы не повторить искажения исходного HUD. DXVK остается без изменений.

Верификация: статическая сборка PE32/x86 и offline-проверки оригинальных PC
архивов. Категория 4 проверяет атомарный набор из HAVOKS/HAVOKMOP/SKELETON;
это не доказывает игровую загрузку physics graphs или разрушений. В реальной
игре эта версия ещё НЕ ИСПЫТАНА. Она не содержит
консольных моделей/текстур и НЕ является готовым ремастером. Конвертер всех
Xenos FX/LOD/теней, render states и недостающих PC-материалов ещё не создан.

Дополнение к категориям ресурсов:
  Category=11 — единый sidecar полного набора из 19 PC-совместимых ARC и
  index.ind: MODELS, SHADEREF, TEXTURES, HAVOKS, HAVOKMOP, PCLEFFEC,
  QUICKDAT, SKELETON, SOUNDS, FMODPROJ, WAVEBANK, DATASETS, ANIMATIO,
  OBJECTS, QDMETADA, FONTS, BINARIES, SURFACED и TONEMAPC. Все файлы
  должны происходить из одного проверенного поколения. Пропуски,
  дубликаты и неизвестные имена отвергаются до установки хука.
  Category=11 маршрутизирует готовые PC-совместимые архивы; она не
  конвертирует сырые Xbox-записи и не доказывает игровую корректность.


Category=11: полный набор Advance485 (19 ARC + index.ind).
Перед включением используйте stage_hulk_pc_retail_sidecar.py: он проверяет
20 SHA-256, все 26 групп IND, каталоги ARC и копирует архивы без изменения
байтов. Для DATASETS.ARC (~674 MiB) и TEXTURES.ARC (~1.46 GiB) Category=11
использует отдельный лимит до границы Win32 <2 GiB и не ждёт particle_ready.
Это маршрутизация уже конвертированного PC-набора, а не игровая сертификация.

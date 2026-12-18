chernobyl-soc/
├── .github/workflows/build.yml        # Сборка Windows .exe БЕЗ SSE 4.2 + проверка objdump + архив
├── tools/generate_gamedata.py         # Генератор 70+ папок/файлов, PBR-текстур, нормалей, шейдеров, WAV
├── src/
│   ├── gl_loader.h / gl_loader.cpp    # Загрузчик OpenGL 3.3 Core (0 внешних зависимостей!)
│   ├── math3d.h                       # Векторы и матрицы (чистый C++, без AVX/SSE4.2 интринсиков)
│   ├── assets.h / assets.cpp          # TGA-загрузчик, шейдеры, GDI-шрифт (кириллица UTF-8), waveOut-микшер
│   ├── world.h / world.cpp            # Точная 1:1 геометрия Деревни новичков + бункер Сидоровича + NPC
│   ├── ui.h / ui.cpp                  # Главное меню, опции, HUD, инвентарь, ПДА/карта, торговля и диалоги
│   ├── game.h / game.cpp              # Рендер (тени, нормали, динамический свет, HDR), физика, квесты, сейвы
│   └── main.cpp                       # Win32 окно, OpenGL 3.3 Core контекст, мышь, главный цикл
└── (после запуска build.yml внутри dist/)
    ├── RUN_GAME.bat
    ├── fsgame.ltx
    ├── bin/XR_3DA.exe                 # Статическая сборка (не требует DLL и SSE 4.2!)
    ├── user/{logs,savedgames}/
    └── gamedata/
        ├── config/{creatures,gameplay,misc,text/rus,ui,weapons,weathers}/
        ├── levels/l01_escape/         # level.ltx, level.spawn, level.snd_env, village_map.cfg, ...
        ├── meshes/{actors,objects,veh}/
        ├── scripts/                   # xr_logic.script, escape_dialog.script, trader_sidorovich.script, ...
        ├── shaders/                   # Реальные GLSL 330 Core шейдеры (загружаются движком!)
        ├── textures/{terrain,crete,wall,roof,wood,veh,act,prop}/  # 512x512 TGA + *_nrm.tga
        └── sounds/{ambient,actor,weapons,detectors,interface}/    # Реальные 16-bit WAV
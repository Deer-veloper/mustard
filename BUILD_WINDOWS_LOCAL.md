# Mustard lokal unter Windows bauen

Ziel: denselben Stand wie der GitHub-Build selbst bauen, ohne GitHub-Binaries.

## Benötigt

| Was | Version | Hinweis |
|---|---|---|
| Visual Studio Build Tools oder Community | 2022 oder 2026 | Workload "Desktop development with C++" (bringt MSVC, Windows SDK, CMake mit) |
| Git | aktuell | |
| Python | 3.x | nur für `aqtinstall` (Qt ohne Qt-Account) |
| Qt | 6.8.3, `win64_msvc2022_64` | `pip install aqtinstall==3.3.0` dann `aqt install-qt windows desktop 6.8.3 win64_msvc2022_64 -O C:\Qt` |
| OpenCASCADE | 8.0.0, vc14-64 | gleiches ZIP wie CI: `https://www.fougue.pro/share/bin/OpenCASCADE-8.0.0-vc14-64.zip`, SHA256 `0e31fc307db958daa663dc67e2cdaf99fe35836640a95bb3586f93064311facf` |

Assimp wird für STEP nicht gebraucht und bleibt hier aus.
MinGW/GCC geht nicht mit den fertigen OCCT-Binaries (die sind mit MSVC gebaut).

## Bauen ("x64 Native Tools Command Prompt")

```bat
git clone https://github.com/Deer-veloper/mustard.git
cd mustard
git checkout claude/project-thread-exqa14
mkdir build && cd build
cmake .. -DMayo_PostBuildCopyRuntimeDLLs=ON ^
  -DCMAKE_PREFIX_PATH=C:\Qt\6.8.3\msvc2022_64 ^
  -DOpenCASCADE_DIR=C:\libs\OpenCASCADE-8.0.0-vc14-64\opencascade-8.0.0
cmake --build . --config Release --parallel
```

Ergebnis: `build\Release\mustard.exe`. Qt-DLLs ggf. mit
`C:\Qt\6.8.3\msvc2022_64\bin\windeployqt.exe build\Release\mustard.exe` dazukopieren.

## GitHub-Build prüfen

```bat
gh attestation verify mustard.exe --repo Deer-veloper/mustard
```

Prüft die Signatur: diese exe wurde vom Workflow aus genau diesem Commit gebaut.
Die SHA256 aller Dateien stehen in der Zusammenfassung des Actions-Laufs.
Ein Byte-genauer Vergleich mit dem eigenen Build klappt bei MSVC meist nicht
(Zeitstempel, Pfade); aussagekräftig ist die Attestation plus die eigene Code-Prüfung.

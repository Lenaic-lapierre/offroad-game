@echo off
rem Lance le jeu directement, sans ouvrir l'editeur d'Unreal. Un double-clic suffit.
setlocal
set "ENGINE="
for /f "tokens=2,*" %%A in ('%SystemRoot%\System32\reg.exe query "HKLM\SOFTWARE\EpicGames\Unreal Engine\5.8" /v InstalledDirectory 2^>nul ^| %SystemRoot%\System32\find.exe "REG_SZ"') do set "ENGINE=%%B"
if not defined ENGINE for /f "tokens=2,*" %%A in ('%SystemRoot%\System32\reg.exe query "HKCU\SOFTWARE\Epic Games\Unreal Engine\Builds" /v 5.8 2^>nul ^| %SystemRoot%\System32\find.exe "REG_SZ"') do set "ENGINE=%%B"
if not defined ENGINE goto missing
if not exist "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" goto missing
start "" "%ENGINE%\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0Offroad.uproject" -game %*
exit /b 0
:missing
echo Unreal Engine 5.8 est introuvable. Installe-le avec le lanceur Epic Games, puis relance ce fichier.
pause
exit /b 1

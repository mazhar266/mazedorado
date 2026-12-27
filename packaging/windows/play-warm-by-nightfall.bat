@echo off
rem Starts the 3D sample game. Options of maze_player can follow, for example --fullscreen.
if not exist "%~dp0maze_player.exe" goto missing
if not exist "%~dp0samples\warm-by-nightfall\project.json" goto missing
start "" "%~dp0maze_player.exe" "%~dp0samples\warm-by-nightfall" %*
exit /b 0

:missing
echo The game was not found beside this file.
echo Unpack the whole ZIP file first: right click it and choose "Extract All...".
pause
exit /b 1

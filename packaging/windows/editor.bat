@echo off
rem Starts the editor. The folder of a project can follow; you can also drop it on this file.
if not exist "%~dp0maze_editor.exe" goto missing
start "" "%~dp0maze_editor.exe" %*
exit /b 0

:missing
echo The editor was not found beside this file.
echo Unpack the whole ZIP file first: right click it and choose "Extract All...".
pause
exit /b 1

@echo off
setlocal
set "DEST=%LOCALAPPDATA%\Equix"

if exist "%DEST%\Equix.dll" (
    echo Unregistering Equix COM Add-in...
    regsvr32 /u /s "%DEST%\Equix.dll"
)

if exist "%DEST%" (
    echo Removing "%DEST%"...
    rmdir /S /Q "%DEST%"
)

echo Equix uninstalled.
endlocal

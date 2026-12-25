@echo off
setlocal
set "SRC=%~dp0.."
set "DEST=%LOCALAPPDATA%\Equix"

echo Installing Equix to "%DEST%"...
if not exist "%DEST%" mkdir "%DEST%"
if not exist "%DEST%\ui" mkdir "%DEST%\ui"

copy /Y "%SRC%\Equix.dll" "%DEST%\Equix.dll" >nul || exit /b 1
copy /Y "%SRC%\WebView2Loader.dll" "%DEST%\WebView2Loader.dll" >nul || exit /b 1
xcopy /E /I /Y "%SRC%\ui" "%DEST%\ui" >nul || exit /b 1

echo Registering Equix COM Add-in (HKCU, no admin required)...
regsvr32 /s "%DEST%\Equix.dll"
if errorlevel 1 (
    echo ERROR: regsvr32 failed.
    exit /b 1
)

echo Done! Restart Microsoft Word or PowerPoint to see the Equix tab.
endlocal

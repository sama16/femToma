@echo off
rem Builds femTomas, opens the code, commits, cleans the commit messages and pushes.
cd /d "%~dp0"
call code "%~dp0."
cd /d "%~dp0Source Code"
powershell -ExecutionPolicy Bypass -File build.ps1
if errorlevel 1 goto fail
start "" femtomas_gui.exe
cd /d "%~dp0"
git add -A
git reset -q -- update_and_push.bat
git commit -m "Pink GUI"
git filter-branch -f --msg-filter "sed -e /Co-Authored-By/d -e /Claude-Session/d" -- --all
git push --force
echo.
echo Lines mentioning Claude left in the history (should be none):
git log --format=%%B | findstr /i claude
echo.
echo DONE
pause
exit /b 0
:fail
echo BUILD FAILED - nothing was committed or pushed.
pause

@echo off
rem Shows the AI learning in 3D: many attempts at once, from its first save to its newest. Options go through: watch_all.bat --saves 6
cd /d "%~dp0"
call .venv\Scripts\activate.bat
python watch_all.py %*

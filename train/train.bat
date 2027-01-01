@echo off
rem Starts training, or goes on where it stopped. Ctrl+C saves and stops. Options go through: train.bat --hours 6
cd /d "%~dp0"
call .venv\Scripts\activate.bat
python train.py %*

@echo off
rem Gets Python packages into the folder .venv and measures how fast this PC trains. Run it once.
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 (
    echo Python is missing. Run this, close the window, open a new one and start setup.bat again:
    echo     winget install Python.Python.3.13
    exit /b 1
)
if not exist .venv py -3 -m venv .venv
if errorlevel 1 exit /b 1
call .venv\Scripts\activate.bat
python -m pip install --upgrade pip
python -m pip install numpy
if errorlevel 1 exit /b 1
rem CUDA 13.0 runs on RTX 20 cards and newer, the 50 series too. With +cu130 in the name pip also replaces another build of 2.14.1.
python -m pip install torch==2.14.1+cu130 --index-url https://download.pytorch.org/whl/cu130
if errorlevel 1 exit /b 1
python test_python.py
if errorlevel 1 exit /b 1
python card.py
if errorlevel 1 exit /b 1
python speed.py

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
rem CUDA 12.6 also runs with older graphics drivers. About 2.5 GB.
python -m pip install torch==2.14.1 --index-url https://download.pytorch.org/whl/cu126
if errorlevel 1 exit /b 1
python test_python.py
if errorlevel 1 exit /b 1
python speed.py

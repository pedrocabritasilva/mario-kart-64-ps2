@echo off
pip install pillow pyinstaller
pyinstaller --onefile --windowed --name MK64PS2_TextureTool mk64ps2_tex_gui.py
echo Built dist\MK64PS2_TextureTool.exe!
pause

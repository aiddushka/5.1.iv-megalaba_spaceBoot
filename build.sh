#!/usr/bin/env bash
# Сборка всех компонентов SpaceBoot.
set -e
cd "$(dirname "$0")"
mkdir -p build

echo "[1/4] MBR (первая ступень)"
nasm -f bin -isrc/ src/mbr.asm -o build/mbr.bin

echo "[2/4] Вторая ступень (игра + пароль + меню)"
nasm -f bin -isrc/ src/stage2.asm -o build/stage2.bin

echo "[3/4] Игрушечная ОС (для проверки chainload)"
nasm -f bin src/toyos.asm   -o build/toyos.bin

echo "[4/4] SETPASS.COM (настройка пароля из DOS)"
nasm -f bin src/setpass.asm -o build/SETPASS.COM

printf "MBR=%d байт  stage2=%d байт (%d сект.)  SETPASS=%d байт\n" \
  "$(stat -c%s build/mbr.bin)" \
  "$(stat -c%s build/stage2.bin)" \
  "$(( ( $(stat -c%s build/stage2.bin) + 511 ) / 512 ))" \
  "$(stat -c%s build/SETPASS.COM)"
echo "Готово. Образ: PYTHONPATH=tools python3 tools/mkimage.py [секунды] [пароль]"

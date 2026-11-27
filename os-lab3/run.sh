#!/bin/bash
# Сборка и полная проверка модуля tsu по всем пунктам лабы.
# Запуск (из Ubuntu):  bash "/mnt/c/Users/Я теюя люблю/Desktop/юникс 4/lab4-unix/ОС/run.sh"
set -e

SRC="$(cd "$(dirname "$0")" && pwd)"
WORK="$HOME/lab4"          # kbuild не любит пробелы/кириллицу в пути, собираем здесь

step() { echo; echo "=== $* ==="; }

step "Копирую исходники в $WORK"
mkdir -p "$WORK"
cp "$SRC/tsu.c" "$SRC/Makefile" "$WORK/"
cd "$WORK"
sed -i 's/\r$//' tsu.c Makefile   # на случай Windows-переводов строк

step "Сборка: make"
make clean >/dev/null 2>&1 || true
make
ls -l tsu.ko
modinfo tsu.ko | grep -E '^(filename|license|description|vermagic)'

# если модуль остался загруженным с прошлого раза — выгрузим
if lsmod | grep -q '^tsu '; then sudo rmmod tsu; fi

step "Загрузка: sudo insmod tsu.ko"
sudo dmesg -C
sudo insmod tsu.ko
lsmod | grep -E '^(Module|tsu )'

step "dmesg после загрузки"
sudo dmesg | tail -n 3

step "ls -l /proc/tsulab"
ls -l /proc/tsulab

step "cat /proc/tsulab"
cat /proc/tsulab

step "Выгрузка: sudo rmmod tsu"
sudo rmmod tsu

step "dmesg после выгрузки"
sudo dmesg | tail -n 3

step "Проверка, что /proc/tsulab удалён"
if [ -e /proc/tsulab ]; then echo "ОШИБКА: файл остался"; exit 1; else echo "/proc/tsulab больше нет — ок"; fi

echo
echo "Все пункты лабы выполнены."

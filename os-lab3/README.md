# Лабораторная 4: модуль ядра Linux и работа с /proc

## Файлы

| Файл | Назначение |
|---|---|
| `tsu.c` | Исходный код модуля ядра |
| `Makefile` | Сборка модуля через систему сборки ядра (kbuild) → `tsu.ko` |
| `run.sh` | Сборка и проверка всех пунктов задания одной командой |
| `kcrc2symvers.py` | Вспомогательный: делает `Module.symvers` из CRC работающего ядра (нужен только для WSL) |

## Что делает модуль

* при загрузке (`insmod`) пишет в `dmesg`: `Welcome to the Tomsk State University`
  и создаёт файл `/proc/tsulab`;
* при чтении `/proc/tsulab` вычисляет, сколько секунд осталось до начала сессии
  (21.12.2026 00:00 по Томску), и выводит это же в днях/часах/минутах/секундах;
* при выгрузке (`rmmod`) удаляет `/proc/tsulab` и пишет в `dmesg`:
  `Tomsk State University forever!`.

## Как запустить (Ubuntu в WSL)

Открыть терминал Ubuntu и выполнить:

```bash
bash "/mnt/c/Users/Я теюя люблю/Desktop/юникс 4/lab4-unix/ОС/run.sh"
```

Или вручную:

```bash
mkdir -p ~/lab4 && cp "/mnt/c/Users/Я теюя люблю/Desktop/юникс 4/lab4-unix/ОС/"{tsu.c,Makefile} ~/lab4/ && cd ~/lab4
make                    # появится tsu.ko
sudo insmod tsu.ko      # загрузить модуль
sudo dmesg | tail -n 2  # Welcome to the Tomsk State University
cat /proc/tsulab        # секунды до сессии
sudo rmmod tsu          # выгрузить модуль
sudo dmesg | tail -n 2  # Tomsk State University forever!
ls /proc/tsulab         # файла больше нет
```

Собирать нужно в `~/lab4`, а не прямо в папке на рабочем столе: система сборки ядра
не работает с путями, где есть пробелы.

### Почему WSL потребовал подготовки

У WSL2 своё ядро от Microsoft (`6.18.33.2-microsoft-standard-WSL2`), пакета
`linux-headers` для него в apt нет. Что было сделано:

1. Исходники именно этой версии ядра (тег `linux-msft-wsl-6.18.33.2` из
   github.com/microsoft/WSL2-Linux-Kernel) скачаны в `/usr/src/wsl-kernel`, настроены
   по конфигу работающего ядра (`/proc/config.gz`) и подготовлены к сборке модулей
   (`make vmlinux`, `make LOCALVERSION= modules_prepare` — чтобы версия была без лишнего `+`).
2. В ядре включён `CONFIG_MODVERSIONS`: при `insmod` ядро сверяет контрольные суммы (CRC)
   каждой используемой функции. Ядро Microsoft собрано gcc 13.2, а в Ubuntu gcc 15, из-за
   этого CRC в своей сборке получились другими (`disagrees about version of symbol
   module_layout`). Поэтому `Module.symvers` сгенерирован скриптом `kcrc2symvers.py`
   из **настоящих** CRC работающего ядра — они прочитаны из таблиц `__ksymtab`/`__kcrctab`
   через `/proc/kallsyms` и `/proc/kcore`.
3. На `/lib/modules/$(uname -r)/build` сделана ссылка на эти исходники, поэтому работает
   обычный `make`, как на любом Linux (а Makefile на всякий случай сам подставляет
   `/usr/src/wsl-kernel`, если ссылки нет).

На обычной Ubuntu (виртуалка) достаточно `sudo apt install build-essential linux-headers-$(uname -r)`.

## Как это устроено (для защиты)

* **Модуль ядра** — код, загружаемый в работающее ядро без перезагрузки. В нём нет `main()`:
  точки входа задаются макросами `module_init()` (вызывается при `insmod`) и
  `module_exit()` (при `rmmod`). Нет libc: вместо `printf` — `printk`/`pr_info`,
  вывод идёт в кольцевой буфер ядра, который читает `dmesg`.
* **`MODULE_LICENSE("GPL")`** — без него ядро помечается как «tainted» и часть
  функций ядра (экспортированных только для GPL) модулю недоступна.
* **`__init` / `__exit`** — код инициализации после загрузки выгружается из памяти.
* **`/proc`** — виртуальная ФС: файлов нет на диске, содержимое генерирует функция модуля
  в момент чтения. Поэтому значение при каждом `cat` новое.
* **`proc_create(имя, права, родитель, &proc_ops)`** — создаёт файл; родитель `NULL` = корень `/proc`.
  `struct proc_ops` (ядра ≥ 5.6) задаёт обработчики открытия/чтения/закрытия.
* **`seq_file` (`single_open` + `seq_printf`)** — стандартный способ отдавать текст из `/proc`:
  сам разбирается с буферами и смещениями при чтении частями.
* **`proc_remove()` в exit-функции обязателен**: иначе после выгрузки в `/proc` останется
  файл, указывающий на выгруженный код, и обращение к нему уронит ядро.
* **`ktime_get_real_seconds()`** — текущее время (Unix time) в ядре, аналог `time()`.
* **`insmod` vs `modprobe`**: `insmod` грузит конкретный файл, `modprobe` ищет модуль
  в `/lib/modules/...` и подтягивает зависимости.
* **Makefile**: `obj-m += tsu.o` говорит kbuild собрать модуль `tsu.ko` из `tsu.c`;
  `make -C $(KDIR) M=$(CURDIR) modules` запускает сборку ядра только для нашей папки.

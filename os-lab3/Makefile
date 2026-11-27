obj-m += tsu.o

# Каталог сборки ядра: заголовки текущего ядра, а если их нет (WSL после
# перезапуска) — подготовленные исходники ядра WSL в /usr/src/wsl-kernel.
# Можно переопределить: make KDIR=/путь/к/исходникам/ядра
KDIR ?= $(firstword $(wildcard /lib/modules/$(shell uname -r)/build) /usr/src/wsl-kernel)

all:
	$(MAKE) -C $(KDIR) M=$(CURDIR) modules

clean:
	$(MAKE) -C $(KDIR) M=$(CURDIR) clean

obj-m += fan_driver.o

KDIR ?= /home/chnam24/buildroot-2023.11.1/output/build/linux-custom

all:
	make ARCH=arm CROSS_COMPILE=/home/chnam24/buildroot-2023.11.1/output/host/bin/arm-buildroot-linux-gnueabihf- -C $(KDIR) M=$(PWD) modules

clean:
	make -C $(KDIR) M=$(PWD) clean
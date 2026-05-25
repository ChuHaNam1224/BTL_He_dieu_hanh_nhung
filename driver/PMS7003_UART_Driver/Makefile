obj-m += pms7003_driver.o

KDIR = /home/chnam24/buildroot-2023.11.1/output/build/linux-custom
CROSS = /home/chnam24/buildroot-2023.11.1/output/host/bin/arm-buildroot-linux-gnueabihf-

all:
	$(MAKE) ARCH=arm CROSS_COMPILE=$(CROSS) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) ARCH=arm CROSS_COMPILE=$(CROSS) -C $(KDIR) M=$(PWD) clean
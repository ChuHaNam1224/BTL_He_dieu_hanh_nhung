#include <linux/module.h>
#define INCLUDE_VERMAGIC
#include <linux/build-salt.h>
#include <linux/vermagic.h>
#include <linux/compiler.h>

BUILD_SALT;

MODULE_INFO(vermagic, VERMAGIC_STRING);
MODULE_INFO(name, KBUILD_MODNAME);

__visible struct module __this_module
__section(".gnu.linkonce.this_module") = {
	.name = KBUILD_MODNAME,
	.init = init_module,
#ifdef CONFIG_MODULE_UNLOAD
	.exit = cleanup_module,
#endif
	.arch = MODULE_ARCH_INIT,
};

#ifdef CONFIG_RETPOLINE
MODULE_INFO(retpoline, "Y");
#endif

static const struct modversion_info ____versions[]
__used __section("__versions") = {
	{ 0xdce4904f, "module_layout" },
	{ 0xaaa830e2, "driver_unregister" },
	{ 0x1dd2b47e, "__spi_register_driver" },
	{ 0x2cfde9a2, "warn_slowpath_fmt" },
	{ 0x999e8297, "vfree" },
	{ 0xd6ee688f, "vmalloc" },
	{ 0xd9ce8f0c, "strnlen" },
	{ 0x67ea780, "mutex_unlock" },
	{ 0xae353d77, "arm_copy_from_user" },
	{ 0xc271c3be, "mutex_lock" },
	{ 0xa029ff59, "_dev_info" },
	{ 0xd5ba6002, "_dev_err" },
	{ 0x1f9271e4, "dev_err_probe" },
	{ 0xc9972379, "misc_register" },
	{ 0x800e4aae, "spi_setup" },
	{ 0x493e45be, "devm_gpiod_get_optional" },
	{ 0xc8e77709, "devm_gpiod_get" },
	{ 0xe346f67a, "__mutex_init" },
	{ 0x4ae8123d, "devm_kmalloc" },
	{ 0xeaf093f4, "kmalloc_caches" },
	{ 0x37a0cba, "kfree" },
	{ 0xea05b356, "kmem_cache_alloc_trace" },
	{ 0x8f678b07, "__stack_chk_guard" },
	{ 0x86332725, "__stack_chk_fail" },
	{ 0x9b692246, "spi_sync" },
	{ 0x5f754e5a, "memset" },
	{ 0xf9a482f9, "msleep" },
	{ 0xde8a1c4c, "gpiod_set_value_cansleep" },
	{ 0x40eef1e7, "misc_deregister" },
	{ 0xefd6cf06, "__aeabi_unwind_cpp_pr0" },
};

MODULE_INFO(depends, "");

MODULE_ALIAS("spi:ili9341-spi");
MODULE_ALIAS("spi:ili9341");
MODULE_ALIAS("of:N*T*Ctft,ili9341-spi");
MODULE_ALIAS("of:N*T*Ctft,ili9341-spiC*");

MODULE_INFO(srcversion, "6751A62F214CBB3E25B1330");

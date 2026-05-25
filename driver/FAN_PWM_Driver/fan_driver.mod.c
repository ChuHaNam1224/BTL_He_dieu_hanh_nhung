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
	{ 0xa526c524, "platform_driver_unregister" },
	{ 0x2a30c2b1, "__platform_driver_register" },
	{ 0x40eef1e7, "misc_deregister" },
	{ 0x97934ecf, "del_timer_sync" },
	{ 0x9d57bbaf, "pwm_apply_state" },
	{ 0x8c8569cb, "kstrtoint" },
	{ 0xae353d77, "arm_copy_from_user" },
	{ 0xd5ba6002, "_dev_err" },
	{ 0xa38a5346, "_dev_warn" },
	{ 0xa029ff59, "_dev_info" },
	{ 0xc9972379, "misc_register" },
	{ 0xc6f46339, "init_timer_key" },
	{ 0x98650973, "devm_request_threaded_irq" },
	{ 0x9f1667a4, "gpiod_to_irq" },
	{ 0x493e45be, "devm_gpiod_get_optional" },
	{ 0x5aa71e4e, "devm_pwm_get" },
	{ 0x4ae8123d, "devm_kmalloc" },
	{ 0x526c3a6c, "jiffies" },
	{ 0xc38c83b8, "mod_timer" },
	{ 0xefd6cf06, "__aeabi_unwind_cpp_pr0" },
	{ 0x8f678b07, "__stack_chk_guard" },
	{ 0x86332725, "__stack_chk_fail" },
	{ 0x51a910c0, "arm_copy_to_user" },
	{ 0xc358aaf8, "snprintf" },
	{ 0x5f754e5a, "memset" },
};

MODULE_INFO(depends, "");

MODULE_ALIAS("of:N*T*Ccustom,smart-fan");
MODULE_ALIAS("of:N*T*Ccustom,smart-fanC*");

MODULE_INFO(srcversion, "87609DB04B85C09A1010BF0");

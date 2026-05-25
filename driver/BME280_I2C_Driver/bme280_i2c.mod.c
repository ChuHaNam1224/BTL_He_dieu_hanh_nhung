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
	{ 0x2e9ea66b, "nonseekable_open" },
	{ 0x85a9e192, "i2c_del_driver" },
	{ 0x2d953d09, "i2c_register_driver" },
	{ 0x51a910c0, "arm_copy_to_user" },
	{ 0x8f678b07, "__stack_chk_guard" },
	{ 0x86332725, "__stack_chk_fail" },
	{ 0xc5850110, "printk" },
	{ 0xc9972379, "misc_register" },
	{ 0x1ff985d6, "i2c_smbus_write_byte_data" },
	{ 0x1efc9da, "i2c_smbus_read_i2c_block_data" },
	{ 0x4ae8123d, "devm_kmalloc" },
	{ 0xefd6cf06, "__aeabi_unwind_cpp_pr0" },
	{ 0x40eef1e7, "misc_deregister" },
};

MODULE_INFO(depends, "");


MODULE_INFO(srcversion, "246287CE3EB5AA7FC527F50");

#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/pwm.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/interrupt.h>
#include <linux/gpio/consumer.h>
#include <linux/timer.h>
#include <linux/jiffies.h>

#define PWM_PERIOD_NS 40000 // Tần số 25kHz cho quạt

struct fan_dev {
    struct pwm_device *pwm;
    struct gpio_desc *tach_gpio;
    int tach_irq;
    atomic_t pulse_count;
    int current_rpm;
    struct timer_list rpm_timer;
    struct miscdevice miscdev;
};

/* ========================================================== */
/* KHỐI ĐỌC RPM (NGẮT & TIMER)                                */
/* ========================================================== */

/* Trình phục vụ ngắt: Mỗi khi có sườn xuống trên dây TACH */
static irqreturn_t tach_irq_handler(int irq, void *dev_id) {
    struct fan_dev *fan = (struct fan_dev *)dev_id;
    atomic_inc(&fan->pulse_count); // Tăng đếm xung an toàn (Atomic)
    return IRQ_HANDLED;
}

/* Timer chạy ngầm mỗi 1000ms (1 giây) để chốt sổ RPM */
static void rpm_timer_cb(struct timer_list *t) {
    // Kỹ thuật chuẩn: Lấy cấu trúc fan_dev từ con trỏ timer
    struct fan_dev *fan = from_timer(fan, t, rpm_timer);
    
    // Rút số xung đếm được và reset về 0 ngay lập tức
    int pulses = atomic_xchg(&fan->pulse_count, 0);
    
    // Quạt PC tạo ra 2 xung / 1 vòng quay.
    // RPM = (pulses / 2) * 60 = pulses * 30
    fan->current_rpm = pulses * 30;

    // Hẹn giờ chạy lại sau 1 giây nữa
    mod_timer(&fan->rpm_timer, jiffies + msecs_to_jiffies(1000));
}

/* ========================================================== */
/* GIAO TIẾP VỚI USER SPACE (READ / WRITE)                    */
/* ========================================================== */

/* Hàm Read: Gửi RPM thực tế lên App */
static ssize_t fan_read(struct file *file, char __user *buf, size_t count, loff_t *ppos) {
    struct fan_dev *fan = container_of(file->private_data, struct fan_dev, miscdev);
    char kbuf[32];
    int len;

    if (*ppos > 0) return 0; // Tránh đọc lặp vô tận khi dùng lệnh 'cat'

    len = snprintf(kbuf, sizeof(kbuf), "%d\n", fan->current_rpm);
    if (copy_to_user(buf, kbuf, len)) return -EFAULT;
    
    *ppos = len;
    return len;
}

/* Hàm Write: Nhận % PWM từ App để băm xung */
static ssize_t fan_write(struct file *file, const char __user *buf, size_t count, loff_t *ppos) {
    struct fan_dev *fan = container_of(file->private_data, struct fan_dev, miscdev);
    char kbuf[16];
    int percent;
    long duty_ns;

    if (count > sizeof(kbuf) - 1) count = sizeof(kbuf) - 1;
    if (copy_from_user(kbuf, buf, count)) return -EFAULT;
    kbuf[count] = '\0';

    if (kstrtoint(kbuf, 10, &percent) != 0) return -EINVAL;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;

    duty_ns = (PWM_PERIOD_NS * percent) / 100;
    pwm_config(fan->pwm, duty_ns, PWM_PERIOD_NS);

    if (percent > 0) pwm_enable(fan->pwm);
    else pwm_disable(fan->pwm);

    return count;
}

static const struct file_operations fan_fops = {
    .owner = THIS_MODULE,
    .read = fan_read,
    .write = fan_write,
};

/* ========================================================== */
/* KHỞI TẠO VÀ GỠ DRIVER                                      */
/* ========================================================== */
static int fan_probe(struct platform_device *pdev) {
    struct fan_dev *fan;
    int ret;

    fan = devm_kzalloc(&pdev->dev, sizeof(*fan), GFP_KERNEL);
    if (!fan) return -ENOMEM;

    /* 1. Xin cấp phát PWM */
    fan->pwm = devm_pwm_get(&pdev->dev, NULL);
    if (IS_ERR(fan->pwm)) {
        dev_err(&pdev->dev, "Khong tim thay PWM\n");
        return PTR_ERR(fan->pwm);
    }

    /* 2. Xin cấp phát chân GPIO và kích hoạt ngắt đọc TACH */
    fan->tach_gpio = devm_gpiod_get_optional(&pdev->dev, "tach", GPIOD_IN);
    if (fan->tach_gpio) {
        fan->tach_irq = gpiod_to_irq(fan->tach_gpio);
        
        // Dùng devm_request_irq thay vì request_irq thường để tự động dọn dẹp
        ret = devm_request_irq(&pdev->dev, fan->tach_irq, tach_irq_handler, 
                               IRQF_TRIGGER_FALLING, "fan_tach", fan);
        if (ret == 0) {
            atomic_set(&fan->pulse_count, 0);
            timer_setup(&fan->rpm_timer, rpm_timer_cb, 0);
            mod_timer(&fan->rpm_timer, jiffies + msecs_to_jiffies(1000));
        } else {
            dev_warn(&pdev->dev, "Khong the dang ky ngat cho day TACH\n");
        }
    }

    /* 3. Đăng ký file /dev/smart_fan */
    fan->miscdev.minor = MISC_DYNAMIC_MINOR;
    fan->miscdev.name = "smart_fan";
    fan->miscdev.fops = &fan_fops;
    
    ret = misc_register(&fan->miscdev);
    if (ret) return ret;

    platform_set_drvdata(pdev, fan); // Lưu con trỏ để lúc remove gọi lại
    dev_info(&pdev->dev, "Smart Fan Driver Loaded (/dev/smart_fan)\n");
    return 0;
}

static int fan_remove(struct platform_device *pdev) {
    struct fan_dev *fan = platform_get_drvdata(pdev);

    // Xóa Timer trước để tránh việc Timer chạy ngầm gọi vào vùng nhớ đã hủy
    if (fan->tach_gpio) {
        del_timer_sync(&fan->rpm_timer);
    }
    
    pwm_disable(fan->pwm);
    misc_deregister(&fan->miscdev);
    dev_info(&pdev->dev, "Smart Fan Driver Removed\n");
    return 0;
}

static const struct of_device_id fan_of_match[] = {
    { .compatible = "custom,smart-fan" },
    { },
};
MODULE_DEVICE_TABLE(of, fan_of_match);

static struct platform_driver fan_driver = {
    .driver = { 
        .name = "smart_fan", 
        .of_match_table = fan_of_match, 
    },
    .probe = fan_probe,
    .remove = fan_remove,
};
module_platform_driver(fan_driver);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Chu Ha Nam");
MODULE_DESCRIPTION("Hardware PWM & Tachometer Driver for Smart Fan");
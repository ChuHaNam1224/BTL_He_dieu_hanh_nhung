#include <linux/module.h>
#include <linux/i2c.h>
#include <linux/miscdevice.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/delay.h>

/* Địa chỉ thanh ghi */
#define BME280_REG_CTRL_HUM    0xF2
#define BME280_REG_CTRL_MEAS   0xF4
#define BME280_REG_DATA        0xF7 /* Đọc 8 byte từ F7 đến FE (Press, Temp, Hum) */

struct bme280_data_res {
    int32_t temperature; 
    int32_t humidity;    
};

/* Cấu trúc lưu toàn bộ tham số hiệu chuẩn (Calibration) của Bosch */
struct bme280_calib {
    uint16_t dig_T1;
    int16_t  dig_T2, dig_T3;
    uint8_t  dig_H1;
    int16_t  dig_H2;
    uint8_t  dig_H3;
    int16_t  dig_H4, dig_H5;
    int8_t   dig_H6;
    int32_t  t_fine; /* Biến t_fine bắt buộc phải có để tính độ ẩm */
};

struct bme280_dev {
    struct i2c_client *client;
    struct bme280_calib cal;
    struct miscdevice miscdev;
};

static int bme280_read_regs(struct i2c_client *client, u8 reg, u8 *buf, size_t len) {
    return i2c_smbus_read_i2c_block_data(client, reg, len, buf);
}

/* Hàm bù nhiệt độ chuẩn Bosch (Trả về 0.01 DegC) */
static int32_t compensate_temp(struct bme280_dev *dev, int32_t adc_T) {
    int32_t var1, var2, T;
    var1 = ((((adc_T >> 3) - ((int32_t)dev->cal.dig_T1 << 1))) * ((int32_t)dev->cal.dig_T2)) >> 11;
    var2 = (((((adc_T >> 4) - ((int32_t)dev->cal.dig_T1)) * ((adc_T >> 4) - ((int32_t)dev->cal.dig_T1))) >> 12) * ((int32_t)dev->cal.dig_T3)) >> 14;
    dev->cal.t_fine = var1 + var2;
    T = (dev->cal.t_fine * 5 + 128) >> 8;
    return T;
}

/* Hàm bù độ ẩm chuẩn Bosch (Trả về Q22.10 Format, tức là 1024 = 1% RH) */
static uint32_t compensate_humidity(struct bme280_dev *dev, int32_t adc_H) {
    int32_t v_x1_u32r;

    v_x1_u32r = (dev->cal.t_fine - ((int32_t)76800));
    v_x1_u32r = (((((adc_H << 14) - (((int32_t)dev->cal.dig_H4) << 20) - (((int32_t)dev->cal.dig_H5) * v_x1_u32r)) +
                  ((int32_t)16384)) >> 15) * (((((((v_x1_u32r * ((int32_t)dev->cal.dig_H6)) >> 10) *
                  (((v_x1_u32r * ((int32_t)dev->cal.dig_H3)) >> 11) + ((int32_t)32768))) >> 10) +
                  ((int32_t)2097152)) * ((int32_t)dev->cal.dig_H2) + 8192) >> 14));
    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) * ((int32_t)dev->cal.dig_H1)) >> 4));
    v_x1_u32r = (v_x1_u32r < 0 ? 0 : v_x1_u32r);
    v_x1_u32r = (v_x1_u32r > 419430400 ? 419430400 : v_x1_u32r);
    
    return (uint32_t)(v_x1_u32r >> 12);
}

static ssize_t bme280_read(struct file *file, char __user *buf, size_t count, loff_t *offset) {
    struct bme280_dev *dev = container_of(file->private_data, struct bme280_dev, miscdev);
    u8 raw[8];
    struct bme280_data_res res;
    int32_t adc_T, adc_H;

    /* Đọc 8 bytes bắt đầu từ 0xF7 (Bao gồm: Áp suất, Nhiệt độ, Độ ẩm) */
    bme280_read_regs(dev->client, BME280_REG_DATA, raw, 8);
    
    /* Trích xuất bit thô (Raw ADC) */
    adc_T = (raw[3] << 12) | (raw[4] << 4) | (raw[5] >> 4);
    adc_H = (raw[6] << 8) | raw[7];

    /* TÍNH TOÁN BÙ TRỪ: Bắt buộc phải tính nhiệt độ trước để lấy biến t_fine cho độ ẩm */
    res.temperature = compensate_temp(dev, adc_T);
    res.humidity = compensate_humidity(dev, adc_H);

    if (copy_to_user(buf, &res, sizeof(res))) return -EFAULT;
    return sizeof(res);
}

static const struct file_operations bme280_fops = {
    .owner = THIS_MODULE,
    .open = nonseekable_open,
    .read = bme280_read,
};

static int bme280_probe(struct i2c_client *client, const struct i2c_device_id *id) {
    struct bme280_dev *dev;
    u8 calib_t[6], calib_h1, calib_h_rest[7];

    dev = devm_kzalloc(&client->dev, sizeof(*dev), GFP_KERNEL);
    dev->client = client;

    /* ----- ĐỌC CÁC THANH GHI HIỆU CHUẨN TỪ CHIP ----- */
    /* 1. Nhiệt độ (T1-T3) */
    bme280_read_regs(client, 0x88, calib_t, 6);
    dev->cal.dig_T1 = (calib_t[1] << 8) | calib_t[0];
    dev->cal.dig_T2 = (calib_t[3] << 8) | calib_t[2];
    dev->cal.dig_T3 = (calib_t[5] << 8) | calib_t[4];

    /* 2. Độ ẩm phần 1 (H1) nằm ở địa chỉ lẻ loi 0xA1 */
    bme280_read_regs(client, 0xA1, &calib_h1, 1);
    dev->cal.dig_H1 = calib_h1;

    /* 3. Độ ẩm phần 2 (H2-H6) nằm ở dải 0xE1 đến 0xE7 */
    bme280_read_regs(client, 0xE1, calib_h_rest, 7);
    dev->cal.dig_H2 = (int16_t)((calib_h_rest[1] << 8) | calib_h_rest[0]);
    dev->cal.dig_H3 = calib_h_rest[2];
    dev->cal.dig_H4 = (int16_t)((calib_h_rest[3] << 4) | (calib_h_rest[4] & 0x0F));
    dev->cal.dig_H5 = (int16_t)((calib_h_rest[5] << 4) | (calib_h_rest[4] >> 4));
    dev->cal.dig_H6 = (int8_t)calib_h_rest[6];

    /* ----- CẤU HÌNH CẢM BIẾN ----- */
    /* Lưu ý: BME280 yêu cầu bắt buộc phải ghi CTRL_HUM trước khi ghi CTRL_MEAS */
    i2c_smbus_write_byte_data(client, BME280_REG_CTRL_HUM, 0x01);  // Oversampling x1 cho độ ẩm
    i2c_smbus_write_byte_data(client, BME280_REG_CTRL_MEAS, 0x27); // Oversampling x1 cho Nhiệt/Áp suất, Chế độ Normal

    dev->miscdev.minor = MISC_DYNAMIC_MINOR;
    dev->miscdev.name = "bme280";
    dev->miscdev.fops = &bme280_fops;
    
    misc_register(&dev->miscdev);
    i2c_set_clientdata(client, dev);
    pr_info("BME280 Driver Loaded (Full Calibration)\n");
    return 0;
}

static int bme280_remove(struct i2c_client *client) {
    struct bme280_dev *dev = i2c_get_clientdata(client);
    misc_deregister(&dev->miscdev);
    return 0;
}

static const struct of_device_id bme280_of_match[] = { { .compatible = "custom,bme280" }, { } };
static const struct i2c_device_id bme280_id[] = { { "bme280", 0 }, { } };

static struct i2c_driver bme280_driver = {
    .driver = { .name = "bme280_i2c", .of_match_table = bme280_of_match },
    .probe = bme280_probe,
    .remove = bme280_remove,
    .id_table = bme280_id,
};
module_i2c_driver(bme280_driver);
MODULE_LICENSE("GPL");
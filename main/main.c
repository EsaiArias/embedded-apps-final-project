#include <stdio.h>
#include <inttypes.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_chip_info.h"
#include "esp_flash.h"
#include "esp_system.h"
#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include <driver/ledc.h>

#define BUTTON_GPIO 0

#define BLINK_GPIO 2 
#define BREAD_LED_GPIO 15


#define POT_GND_GPIO 33
#define POT_VOLT_GPIO 14
//#define POT_SAMPLE_GPIO 26

#define LED_PIN 15  //led connected to gpio 15
#define LEDC_CHANNEL LEDC_CHANNEL_0
#define LEDC_TIMER LEDC_TIMER_0
#define LEDC_MODE LEDC_LOW_SPEED_MODE
#define LEDC_DUTY_RES LEDC_TIMER_12_BIT // 12-BIT RESOLUTION
#define DUTY100 4095
#define LEDC_FREQUENCY 50
#define PWM_POT_RIGHT 100
#define PWM_POT_LEFT 525 

const static char *TAG = "INFO";

TaskHandle_t led_handle;
TaskHandle_t pot_handle;
TaskHandle_t motor_handle;
TaskHandle_t limit_handle;

SemaphoreHandle_t xSemaphore;
static int adc_raw;
static int voltage;

int potcycle;

QueueHandle_t buttonQueue;

void IRAM_ATTR boot_button_isr(void* arg) 
{
    int32_t queuevalue = 34;
    xQueueSendFromISR(buttonQueue, &queuevalue, NULL);
}

void task_button_movement(void *arg)
{
    int32_t queuevalue;

    while(1) {
        //dequeue a message 
        xQueueReceive(buttonQueue, &queuevalue, portMAX_DELAY);
        //disable/block the motor task from running
//        if(xSemaphoreTake(xSemaphore, portMAX_DELAY) == pdTRUE)
//        {

            vTaskSuspend(motor_handle);
            printf("hello from button %ld\n", queuevalue);

            ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, PWM_POT_RIGHT);
            ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);

            vTaskDelay(1000 / portTICK_PERIOD_MS);

            ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, PWM_POT_LEFT);
            ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);
            vTaskDelay(1000 / portTICK_PERIOD_MS);

            vTaskResume(motor_handle);

//            xSemaphoreGive(xSemaphore);
//        }    
    }
}

void print_chip_info() 
{
    /*print chip information*/
    esp_chip_info_t chip_info;
    uint32_t flash_size;
    esp_chip_info(&chip_info);
    printf("This is %s chip with %d CPU core(s), %s%s%s%s, ",
           CONFIG_IDF_TARGET,
           chip_info.cores,
           (chip_info.features & CHIP_FEATURE_WIFI_BGN) ? "WiFi" : "",
           (chip_info.features & CHIP_FEATURE_BT) ? "BT" : "",
           (chip_info.features & CHIP_FEATURE_BLE) ? "BLE" : "",
           (chip_info.features & CHIP_FEATURE_IEEE802154) ? ", 802.15.4 (Zigbee)" : "");

    unsigned major_rev = chip_info.revision / 100;
    unsigned minor_rev = chip_info.revision % 100;
    printf("silicon revision v%d.%d, ", major_rev, minor_rev);
    if(esp_flash_get_size(NULL, &flash_size) != ESP_OK) {
        printf("Get flash size failed");
        return;
    }

    printf("%" PRIu32 "MB %s flash\n", flash_size / (uint32_t)(1024 * 1024),
           (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "embedded" : "external");
    
    printf("Minimum free heap size: %" PRIu32 " bytes\n", esp_get_minimum_free_heap_size());

}

void task_led_blink(void *arg)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BLINK_GPIO), //Select the GPIO pin for LED
        .mode = GPIO_MODE_OUTPUT, //set as output mode
        .pull_up_en = GPIO_PULLUP_DISABLE, //disable pull-up mode
        .pull_down_en = GPIO_PULLDOWN_DISABLE,//disable pull-down mode
        .intr_type = GPIO_INTR_DISABLE //disable interrupt
    };
    gpio_config(&io_conf);

    int level = 0;
    while(1) {
        gpio_set_level(BLINK_GPIO, level);
        level = !level;
        vTaskDelay(2000 / portTICK_PERIOD_MS);
    }
}

void task_read_pot(void *arg)
{
    //-------- ADC1 init --------//
    adc_oneshot_unit_handle_t adc_handle;
    adc_oneshot_unit_init_cfg_t init_config = {
        .unit_id = ADC_UNIT_2,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&init_config, &adc_handle));

    //-------- ADC1 config --------//
    adc_oneshot_chan_cfg_t config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc_handle, ADC_CHANNEL_9, &config));

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << POT_GND_GPIO) | (1ULL << POT_VOLT_GPIO), //Select the GPIO pin for potentiometer
        .mode = GPIO_MODE_OUTPUT, //set as output mode
        .pull_up_en = GPIO_PULLUP_DISABLE, //disable pull-up mode
        .pull_down_en = GPIO_PULLDOWN_DISABLE,//disable pull-down mode
        .intr_type = GPIO_INTR_DISABLE //disable interrupt
    };
    gpio_config(&io_conf);

    gpio_set_level(POT_GND_GPIO, 0);
    gpio_set_level(POT_VOLT_GPIO, 1);

    while(1) {
        ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, ADC_CHANNEL_9, &adc_raw));
        voltage = adc_raw*3300/4095;


        vTaskDelay(30 / portTICK_PERIOD_MS);
    }
}

void task_motor_position(void *arg)
{
    //configure LEDC channel
    ledc_timer_config_t ledc_timer = {
        .speed_mode = LEDC_MODE,
        .duty_resolution = LEDC_DUTY_RES,
        .timer_num = LEDC_TIMER,
        .freq_hz = LEDC_FREQUENCY,
    };
    ledc_timer_config(&ledc_timer);

    //configure LEDC channel
    ledc_channel_config_t ledc_channel = {
        .gpio_num = LED_PIN,
        .speed_mode = LEDC_MODE,
        .channel = LEDC_CHANNEL,
        .timer_sel = LEDC_TIMER,
        .duty = 20,
    };
    ledc_channel_config(&ledc_channel);


    while(1) { //update the motor 50 times per second
//        if(xSemaphoreTake(xSemaphore, portMAX_DELAY) == pdTRUE)
//        {
            potcycle = (adc_raw*(PWM_POT_LEFT-PWM_POT_RIGHT))/4095+PWM_POT_RIGHT;
            ledc_set_duty(LEDC_MODE, LEDC_CHANNEL, potcycle);
            ledc_update_duty(LEDC_MODE, LEDC_CHANNEL);
            xSemaphoreGive(xSemaphore);
//        }
        vTaskDelay(20 / portTICK_PERIOD_MS);
    }
}

// }

void interupt_button(void *arg)
{

}

void app_main(void)
{
    print_chip_info();

    buttonQueue = xQueueCreate(5, sizeof(uint32_t));
    xSemaphore = xSemaphoreCreateMutex();

    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << BUTTON_GPIO), //Select the GPIO pin for button
        .mode = GPIO_MODE_INPUT, //set as input mode
        .pull_up_en = GPIO_PULLUP_ENABLE, //enable pull-up mode
        .pull_down_en = GPIO_PULLDOWN_DISABLE,//disable pull-down mode
        .intr_type = GPIO_INTR_NEGEDGE //disable interrupt
    };
    gpio_config(&io_conf);

    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(BUTTON_GPIO, 
        boot_button_isr, (void *) BUTTON_GPIO));

    xTaskCreate(task_led_blink, "LED_TASK", 4096, NULL, 20, &led_handle);
    xTaskCreate(task_read_pot, "LED_TASK", 4096, NULL, 15, &pot_handle);
    xTaskCreate(task_motor_position, "LED_TASK", 4096, NULL, 10, &motor_handle);
    xTaskCreate(task_button_movement, "LIMIT_TASK", 4096, NULL, 17, &limit_handle);

    while(1) {
        ESP_LOGI(TAG, "Hello! ADC%d Channel%d Raw Data: %d %d %d", ADC_UNIT_2, ADC_CHANNEL_2 + 1, adc_raw, voltage, potcycle);

        vTaskDelay(1000 / portTICK_PERIOD_MS);
    }
}
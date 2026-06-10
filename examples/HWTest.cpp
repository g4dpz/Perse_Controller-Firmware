#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include "Devices/Input.h"
#include "Util/Events.h"
#include "Devices/SinglePwmLED.h"
#include "Pins.hpp"
#include "Periph/ADC.h"
#include <esp_adc/adc_oneshot.h>

#ifdef CTRL_TYPE_MISSIONCTRL
#include "Devices/Encoders.h"
#include "Devices/Display.h"
#include "Periph/I2C.h"
#include "Devices/AW9523.h"
#include <esp_spiffs.h>
#endif

#ifdef CTRL_TYPE_MISSIONCTRL
bool initSPIFFS(){
	esp_vfs_spiffs_conf_t conf = {
			.base_path = "/spiffs",
			.partition_label = "storage",
			.max_files = 8,
			.format_if_mount_failed = false
	};

	auto ret = esp_vfs_spiffs_register(&conf);
	if(ret != ESP_OK){
		if(ret == ESP_FAIL){
			printf("FS: Failed to mount or format filesystem\n");
		}else if(ret == ESP_ERR_NOT_FOUND){
			printf("FS: Failed to find SPIFFS partition\n");
		}else{
			printf("FS: Failed to initialize SPIFFS (%s)\n", esp_err_to_name(ret));
		}
		return false;
	}

	return true;
}
#endif

void init(){
#ifdef CTRL_TYPE_MISSIONCTRL
	initSPIFFS();

	auto pairLED = new SinglePwmLED(LED_PAIR, LEDC_CHANNEL_0);
	auto panic1LED = new SinglePwmLED(LED_PANIC_L, LEDC_CHANNEL_1);
	auto panic2LED = new SinglePwmLED(LED_PANIC_R, LEDC_CHANNEL_2);

	for(auto& led : { pairLED, panic1LED, panic2LED }){
		led->setValue(128);
	}


	EventQueue* queue = new EventQueue(12);
	Events::listen(Facility::Input, queue);
	Events::listen(Facility::Encoders, queue);
	auto scanner = new ThreadedClosure([queue](){
		Event evt;
		if(!queue->get(evt, portMAX_DELAY)) return;

		if(evt.facility == Facility::Input){
			auto data = (Input::Data*) evt.data;
			printf("Btn %s %s\n", Input::PinLabels.at(data->btn), data->action == Input::Data::Press ? "press" : "release");
		}else if(evt.facility == Facility::Encoders){
			auto data = (Encoders::Data*) evt.data;
			printf("Enc %s moved %d\n", Encoders::Labels.at(data->enc), data->dir);
		}

		free(evt.data);
	}, "Scanner", 4 * 1024);
	scanner->start();

	auto input = new Input();
	auto encoders = new Encoders();


	auto adc1 = new ADC(ADC_UNIT_1);
	adc_oneshot_chan_cfg_t adcCfg = {
			.atten = ADC_ATTEN_DB_11,
			.bitwidth = ADC_BITWIDTH_12
	};
	adc1->config(ADC_CHANNEL_0, adcCfg);
	adc1->config(ADC_CHANNEL_1, adcCfg);
	adc1->config(ADC_CHANNEL_2, adcCfg);
	adc1->config(ADC_CHANNEL_3, adcCfg);

	auto adcSamples = [](ADC* adc, adc_channel_t chan, const char* name){
		int* val = new int(0);
		auto scanner = new ThreadedClosure([adc, chan, name, val](){
			int newVal = 0;
			adc->read(chan, newVal);
			if(newVal != *val){
				printf("%s: %d\n", name, newVal);
				*val = newVal;
			}
			vTaskDelay(10);
		}, name, 4 * 1024);
		scanner->start();
	};

	//adcSamples(adc1, ADC_CHANNEL_0, "Quality");
	//adcSamples(adc1, ADC_CHANNEL_1, "Battery");
	//adcSamples(adc1, ADC_CHANNEL_2, "Joy-Horizontal");
	//adcSamples(adc1, ADC_CHANNEL_3, "Joy-Vertical");


	auto display = new Display();
	display->getLGFX().drawBmpFile("/spiffs/mars.bmp", 0, 0, 128, 128, 0, 0, 1, 1);

	auto bl = new PWM(PIN_BL, LEDC_CHANNEL_3);
	bl->setDuty(80);


	auto i2c = new I2C(I2C_NUM_0, (gpio_num_t) I2C_SDA, (gpio_num_t) I2C_SCL);
	auto aw = new AW9523(*i2c, 0x5b);
	aw->setCurrentLimit(AW9523::IMAX_1Q);
	for(int i = 0; i < 16; i++){
		aw->pinMode(i, AW9523::OUT);
		aw->write(i, true);
	}

	auto state = new bool(0);
	auto dimmer = new ThreadedClosure([aw, state](){
		for(int i = 0; i < 16; i++){
			aw->write(i, *state);
		}
		*state = !*state;
		vTaskDelay(1000);
	}, "Dimmer", 2048);
	dimmer->start();

#elifdef CTRL_TYPE_BASIC
	// Basic hardware test: test LEDs and buttons
	auto pairLED = new SinglePwmLED(LED_PAIR, LEDC_CHANNEL_0);
	auto warnLED = new SinglePwmLED(LED_WARN, LEDC_CHANNEL_1);

	for(auto& led : { pairLED, warnLED }){
		led->setValue(128);
	}

	EventQueue* queue = new EventQueue(12);
	Events::listen(Facility::Input, queue);
	auto scanner = new ThreadedClosure([queue](){
		Event evt;
		if(!queue->get(evt, portMAX_DELAY)) return;

		if(evt.facility == Facility::Input){
			auto data = (Input::Data*) evt.data;
			printf("Btn %s %s\n", Input::PinLabels.at(data->btn), data->action == Input::Data::Press ? "press" : "release");
		}

		free(evt.data);
	}, "Scanner", 4 * 1024);
	scanner->start();

	auto input = new Input();

	auto adc1 = new ADC(ADC_UNIT_1);
	adc_oneshot_chan_cfg_t adcCfg = {
			.atten = ADC_ATTEN_DB_11,
			.bitwidth = ADC_BITWIDTH_12
	};
	adc1->config(ADC_CHANNEL_0, adcCfg);

	printf("Basic HWTest running\n");
#endif
}

extern "C" void app_main(void){
	init();
	vTaskDelete(nullptr);
}

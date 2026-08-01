#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>
#include <esp_sleep.h>
#include "Periph/WiFiSTA.h"
#include "Periph/SPIFFS.h"
#include "Periph/ADC.h"
#include "Devices/Battery.h"
#include "Devices/Input.h"
#include "Services/TCPClient.h"
#include "Services/Comm.h"
#include "Services/RoverState.h"
#include "LEDService.h"
#include "SinglePwmLED.h"
#include "SingleExpanderLED.h"
#include "Services/Settings.h"
#include "Services/InactivityService.h"
#include "Util/Services.h"
#include "Pins.hpp"
#include "Util/stdafx.h"
#include "Events.h"
#include "JigHWTest/JigHWTest.h"
#include "Util/HWVersion.h"

#ifdef CTRL_TYPE_MISSIONCTRL

#include "Periph/I2C.h"
#include "Devices/Potentiometers.h"
#include "Devices/Display.h"
#include "Devices/Backlight.h"
#include "Devices/AW9523.h"
#include "Devices/Joystick.h"
#include "Devices/Encoders.h"
#include "UISystem/UIThread.h"
#include "Screens/IntroScreen.h"

#elifdef CTRL_TYPE_BASIC

#include "Services/StateMachine.h"
#include "States/PairState.h"
#include "Services/BatteryLowService.h"

#endif

void preShutdown(){
#ifdef CTRL_TYPE_MISSIONCTRL
	if(Backlight* bl = Services.get<Backlight>(Service::Backlight)){
		bl->fadeOut();
	}
#endif

	if(LEDService* led = Services.get<LEDService>(Service::LED)){
		for(int i = 0; i < (uint8_t) LED::COUNT; i++){
			led->off((LED) i);
		}
	}

	//delay to ensure queued LED off instructions are processed
	delayMillis(1000);

#ifdef CTRL_TYPE_BASIC
	//necessary since LED_ARMPINCH (GPIO8) is internally pulled-up in deep sleep
		gpio_config_t conf{
				1 << LED_ARMPINCH, GPIO_MODE_OUTPUT, GPIO_PULLUP_DISABLE, GPIO_PULLDOWN_ENABLE, GPIO_INTR_DISABLE
		};
		gpio_config(&conf);
		gpio_set_level((gpio_num_t) LED_ARMPINCH, 0);
		gpio_hold_en((gpio_num_t) LED_ARMPINCH);
		gpio_deep_sleep_hold_en();
#endif
}

[[noreturn]] void shutdown(){
#ifdef CTRL_TYPE_MISSIONCTRL
	ESP_ERROR_CHECK(esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_AUTO));

	gpio_config_t conf{
		1ULL << PIN_BL, GPIO_MODE_OUTPUT, GPIO_PULLUP_ENABLE, GPIO_PULLDOWN_DISABLE, GPIO_INTR_DISABLE
	};
	gpio_config(&conf);
	gpio_set_level((gpio_num_t) PIN_BL, 1);
	gpio_hold_en((gpio_num_t) PIN_BL);
	gpio_deep_sleep_hold_en();

#endif
	ESP_ERROR_CHECK(esp_sleep_pd_config(ESP_PD_DOMAIN_RC_FAST, ESP_PD_OPTION_AUTO));
	ESP_ERROR_CHECK(esp_sleep_pd_config(ESP_PD_DOMAIN_CPU, ESP_PD_OPTION_AUTO));
	ESP_ERROR_CHECK(esp_sleep_pd_config(ESP_PD_DOMAIN_XTAL, ESP_PD_OPTION_AUTO));
	ESP_ERROR_CHECK(esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL));
	esp_deep_sleep_start();
}

void init(){
	Events::init(64, 32);

	if(JigHWTest::checkJig()){
		printf("Jig\n");
		auto test = new JigHWTest();
		test->start();
		vTaskDelete(nullptr);
	}

	if(!HWVersion::check()){
		while(true){
			vTaskDelay(1000);
			HWVersion::log();
		}
	}

	auto adc = new ADC(ADC_UNIT_1);

	auto battery = new Battery(*adc);
	Services.set<Battery>(Service::Battery, battery);

#ifdef CTRL_TYPE_MISSIONCTRL
	auto i2c = new I2C(I2C_NUM_0, (gpio_num_t) I2C_SDA, (gpio_num_t) I2C_SCL);
	auto aw9523 = new AW9523(*i2c, 0x5b);
	aw9523->setCurrentLimit(AW9523::IMAX_1Q);
#endif

	if(battery->isShutdown()){
	#ifdef CTRL_TYPE_MISSIONCTRL
		aw9523->resetDimOutputs();
	#endif
		shutdown();
		return;
	}

#ifdef CTRL_TYPE_MISSIONCTRL
	auto led = new LEDService();

	// Register expander LEDs
	led->registerLED(LED::CamL4,      new SingleExpanderLED(*aw9523, EXTLED_CAM_L4,      0x20));
	led->registerLED(LED::CamL3,      new SingleExpanderLED(*aw9523, EXTLED_CAM_L3,      0x20));
	led->registerLED(LED::CamL2,      new SingleExpanderLED(*aw9523, EXTLED_CAM_L2,      0x20));
	led->registerLED(LED::CamL1,      new SingleExpanderLED(*aw9523, EXTLED_CAM_L1,      0x20));
	led->registerLED(LED::CamCenter,  new SingleExpanderLED(*aw9523, EXTLED_CAM_0,       0x20));
	led->registerLED(LED::CamR1,      new SingleExpanderLED(*aw9523, EXTLED_CAM_R1,      0x20));
	led->registerLED(LED::CamR2,      new SingleExpanderLED(*aw9523, EXTLED_CAM_R2,      0x20));
	led->registerLED(LED::CamR3,      new SingleExpanderLED(*aw9523, EXTLED_CAM_R3,      0x20));
	led->registerLED(LED::CamR4,      new SingleExpanderLED(*aw9523, EXTLED_CAM_R4,      0x20));
	led->registerLED(LED::Warning,    new SingleExpanderLED(*aw9523, EXTLED_WARN,        0x20));
	led->registerLED(LED::Arm,        new SingleExpanderLED(*aw9523, EXTLED_ARM,         0x06));
	led->registerLED(LED::ArmUp,      new SingleExpanderLED(*aw9523, EXTLED_ARM_UP,      0x06));
	led->registerLED(LED::ArmDown,    new SingleExpanderLED(*aw9523, EXTLED_ARM_DOWN,    0x06));
	led->registerLED(LED::Light,      new SingleExpanderLED(*aw9523, EXTLED_LIGHT,       0x06));
	led->registerLED(LED::PinchOpen,  new SingleExpanderLED(*aw9523, EXTLED_PINCH_OPEN,  0x06));
	led->registerLED(LED::PinchClose, new SingleExpanderLED(*aw9523, EXTLED_PINCH_CLOSE, 0x06));

	// Register PWM LEDs
	led->registerLED(LED::Power,      new SinglePwmLED(LED_POWER, LEDC_CHANNEL_1, 7));
	led->registerLED(LED::Pair,       new SinglePwmLED(LED_PAIR, LEDC_CHANNEL_2, 20));
	led->registerLED(LED::PanicLeft,  new SinglePwmLED(LED_PANIC_L, LEDC_CHANNEL_3, 20));
	led->registerLED(LED::PanicRight, new SinglePwmLED(LED_PANIC_R, LEDC_CHANNEL_4, 20));

	led->begin();
#elifdef CTRL_TYPE_BASIC
	auto led = new LEDService();

	led->registerLED(LED::Power,      new SinglePwmLED(LED_POWER, LEDC_CHANNEL_1, 50, true));
	led->registerLED(LED::Pair,       new SinglePwmLED(LED_PAIR, LEDC_CHANNEL_2, 70));
	led->registerLED(LED::Warning,    new SinglePwmLED(LED_WARN, LEDC_CHANNEL_3, 70));
	led->registerLED(LED::SoundLight, new SinglePwmLED(LED_SOUNDLIGHT, LEDC_CHANNEL_4, 70));
	led->registerLED(LED::ArmPinch,   new SinglePwmLED(LED_ARMPINCH, LEDC_CHANNEL_5, 70));
	led->registerLED(LED::Navigation, new SinglePwmLED(LED_NAVIGATION, LEDC_CHANNEL_0, 70));

	led->begin();
#endif

	Services.set<LEDService>(Service::LED, led);
	led->on(LED::Power);

	auto ret = nvs_flash_init();
	if(ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND){
		ESP_ERROR_CHECK(nvs_flash_erase());
		ret = nvs_flash_init();
	}
	ESP_ERROR_CHECK(ret);

#ifdef CTRL_TYPE_MISSIONCTRL
	const auto spiffs = new SPIFFS();
#endif

	auto settings = new Settings();
	Services.set<Settings>(Service::Settings, settings);

	auto wifi = new WiFiSTA();
	Services.set<WiFiSTA>(Service::WiFi, wifi);
	auto tcp = new TCPClient();
	Services.set<TCPClient>(Service::TCP, tcp);

	auto rover = new RoverState();
	Services.set<RoverState>(Service::RoverState, rover);

	auto comm = new Comm();
	Services.set<Comm>(Service::Comm, comm);

	auto input = new Input();
	Services.set<Input>(Service::Input, input);

#ifdef CTRL_TYPE_MISSIONCTRL
	auto encoders = new Encoders();

	auto joy = new Joystick(*adc);
	Services.set<Joystick>(Service::Joystick, joy);

	auto display = new Display();

	auto bl = new Backlight(LEDC_CHANNEL_0);
	Services.set<Backlight>(Service::Backlight, bl);

	auto uiThread = new UIThread(*display);
	Services.set<UIThread>(Service::UI, uiThread);

	auto potentiometers = new Potentiometers(*adc);
	Services.set<Potentiometers>(Service::Potentiometers, potentiometers);

	uiThread->startScreen(&IntroScreen::createScreen);

	uiThread->start();
	bl->fadeIn();
#elifdef CTRL_TYPE_BASIC
	auto stateMachine = new StateMachine();
	Services.set<StateMachine>(Service::StateMachine, stateMachine);

	stateMachine->transition<PairState>();
	stateMachine->begin();

	auto lowBatteryService = new BatteryLowService();
	Services.set<BatteryLowService>(Service::LowBattery, lowBatteryService);
#endif

	auto inactivityService = new InactivityService();

	battery->setShutdownCallback([](){
		preShutdown();
		shutdown();
	});

	battery->begin();
}

extern "C" void app_main(void){
	init();
	vTaskDelete(nullptr);
}

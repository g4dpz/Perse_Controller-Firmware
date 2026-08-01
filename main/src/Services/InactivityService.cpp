#include "InactivityService.h"
#include <esp_log.h>
#include <climits>
#include "Util/stdafx.h"
#include "Comm.h"
#include "PairService.h"
#include "Util/Services.h"

static const char* TAG = "InactivityService";

InactivityService::InactivityService() : Threaded("Inactivity", 2 * 1024), queue(24){
	Events::listen(Facility::Input, &queue);
	Events::listen(Facility::Encoders, &queue);
	Events::listen(Facility::Potentiometers, &queue);
	Events::listen(Facility::Pair, &queue);
	Events::listen(Facility::TCP, &queue);

	timer = millis();
	start();
}

void InactivityService::loop(){
	// Register task notification on first loop iteration (task handle is now valid)
	if(!notifyRegistered){
		queue.setNotifyTask(getTaskHandle());
		notifyRegistered = true;
	}

	// Process any pending events (non-blocking) to update paired state and reset timer
	processEvents();

	// Calculate how long to sleep until the next timeout expiry
	TickType_t sleepTicks = calculateRemainingTicks();

	if(sleepTicks == 0){
		// Timeout already expired
		onInactive();
		return;
	}

	// Block on task notification with calculated timeout.
	// If notified (activity occurred), loop restarts and processes events.
	// If timeout expires, we check for inactivity.
	uint32_t notifyValue = 0;
	if(xTaskNotifyWait(0, ULONG_MAX, &notifyValue, sleepTicks) == pdTRUE){
		// Woken by activity notification — process events and recalculate
		processEvents();
	}
	// If xTaskNotifyWait returned pdFALSE, the timeout expired.
	// The next loop iteration will re-check remaining time and fire onInactive() if needed.
}

TickType_t InactivityService::calculateRemainingTicks() const{
	uint32_t timeout = paired ? PairedTimeout : UnpairedTimeout;
	uint32_t elapsed = millis() - timer;

	if(elapsed >= timeout){
		return 0;
	}

	uint32_t remaining = timeout - elapsed;
	return pdMS_TO_TICKS(remaining);
}

void InactivityService::processEvents(){
	Event e{};
	// Drain all pending events non-blocking
	while(queue.get(e, 0)){
		if(e.data == nullptr){
			continue;
		}

		bool action = false;
		switch(e.facility){
			case Facility::Encoders:{
				action = true;
				ESP_LOGD(TAG, "Encoders action reset");
				break;
			}
			case Facility::Potentiometers:{
				action = true;
				ESP_LOGD(TAG, "Potentiometers action reset");
				break;
			}
			case Facility::Pair:{
				auto* pairData = (PairService::Event*) e.data;
				action = true;
				paired = pairData->success;
				ESP_LOGD(TAG, "Pair action reset");
				break;
			}
			case Facility::Input:{
				action = true;
				ESP_LOGD(TAG, "Input action reset");
				break;
			}
			case Facility::TCP:{
				auto* tcpData = (TCPClient::Event*) e.data;
				action = true;
				paired = tcpData->status == TCPClient::Event::Status::Connected;
				ESP_LOGD(TAG, "TCP action reset");
				break;
			}
			default:
				break;
		}
		Events::free(e);

		if(action){
			timer = millis();
		}
	}
}

void InactivityService::onInactive(){
	Events::unlisten(&queue);
	ESP_LOGI(TAG, "Inactivity shutdown!");

	extern void shutdown();
	extern void preShutdown();

	preShutdown();
	shutdown();
}

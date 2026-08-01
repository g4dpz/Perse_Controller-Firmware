#ifndef PERSE_MISSIONCTRL_INACTIVITYSERVICE_H
#define PERSE_MISSIONCTRL_INACTIVITYSERVICE_H

#include <atomic>
#include "Threaded.h"
#include "Events.h"

class InactivityService : public Threaded {
public:
	InactivityService();

protected:
	void loop() override;

private:
	void processEvents();
	void onInactive();
	TickType_t calculateRemainingTicks() const;

	uint32_t timer = 0;
	EventQueue queue;
	bool paired = false;
	bool notifyRegistered = false;

	static constexpr uint32_t UnpairedTimeout = 300000; //5 mins
	static constexpr uint32_t PairedTimeout = 600000; //10 mins
};


#endif //PERSE_MISSIONCTRL_INACTIVITYSERVICE_H

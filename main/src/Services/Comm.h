#ifndef PERSE_MISSIONCTRL_COMM_H
#define PERSE_MISSIONCTRL_COMM_H

#include "TCPClient.h"
#include "Threaded.h"
#include "Events.h"
#include <CommData.h>

class Comm : private Threaded {
public:
	struct Event{
		CommType type = CommType::None;
		union{
			struct {
				bool changedOnRover;
				union {
					ArmPos armPos;
					ArmPinch armPinch;
					HeadlightsMode headlights;
					CameraRotation cameraRotation;
					bool noFeed;
				};
			};
			uint8_t batteryPercent;
			ModulePlugData modulePlug;
			ModuleData moduleData;
		};
		uint8_t raw = 0;
	};

	Comm();
	~Comm() override;

	/**
	 * @param angle
	 * @param speed
	 */
	void sendDriveDir(DriveDir dir);
	void sendHeadlights(HeadlightsMode headlights);
	void sendArmPos(ArmPos position);
	void sendArmPinch(ArmPinch pinch);
	void sendCameraRotation(CameraRotation rotation);
	void sendFeedQuality(uint8_t quality);
	void sendModulesEnable(bool enable);
	void sendScanningEnable(bool enable);
	void sendEmergencyMode(bool state);
	void sendAudio(bool audio);
	void sendArmEnabled(bool enabled);
	void sendControllerBatteryCritical(bool value);
	void sendConnectionStrength(ConnectionStrength strength);

private:
	TCPClient& tcp;
	void loop() override;

	void sendPacket(const ControlPacket& packet);
	Event processPacket(const ControlPacket& packet);

	EventQueue queue;

	// Heartbeat state
	uint64_t lastHeartbeatSent = 0;
	uint64_t lastHeartbeatReceived = 0;
	uint8_t heartbeatSeq = 0;

	static constexpr uint32_t HeartbeatIntervalMs = 2000;  // Send every 2 seconds
	static constexpr uint32_t HeartbeatTimeoutMs = 6000;   // 3 missed = disconnect
};

#endif //PERSE_MISSIONCTRL_COMM_H

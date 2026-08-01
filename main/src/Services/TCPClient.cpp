#include "TCPClient.h"
#include "Events.h"
#include <lwip/sockets.h>
#include <esp_log.h>
#include <mutex>
#include <sys/select.h>

static const char* TAG = "TCPClient";

TCPClient::TCPClient(){

}

bool TCPClient::isConnected() const{
	return sock != -1;
}

bool TCPClient::connect(){
	{
		std::lock_guard<std::mutex> lock(fdMut);
		if(sock != -1){
			ESP_LOGE(TAG, "Connect, but already connected");
			return false;
		}

		sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
		if(sock == -1){
			ESP_LOGE(TAG, "Can't create socket, errno=%d: %s", errno, strerror(errno));
			return false;
		}
		timeval to{};
		to.tv_sec = 1;
		to.tv_usec = 0;
		setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, (char*) &to, sizeof(to));


		sockaddr_in addr{};
		addr.sin_family = AF_INET;
		addr.sin_port = htons(6000);
		inet_pton(AF_INET, "11.0.0.1", &addr.sin_addr);
		if(::connect(sock, (sockaddr*) &addr, sizeof(addr)) != 0){
			ESP_LOGE(TAG, "Can't connect to server, errno=%d: %s", errno, strerror(errno));
			close(sock);
			sock = -1;
			return false;
		}
	}

	Event event{ Event::Status::Connected };
	if(!Events::post(Facility::TCP, event)){
		ESP_LOGW(TAG, "Event pool exhausted, TCP connected event dropped");
	}

	ESP_LOGI(TAG, "Connection established");

	return true;
}

void TCPClient::disconnect(){
	{
		std::lock_guard<std::mutex> lock(fdMut);
		if(sock == -1){
			ESP_LOGW(TAG, "Disconnect, but not connected");
			return;
		}

		shutdown(sock, SHUT_RDWR);
		close(sock);
		sock = -1;
	}

	Event event{ Event::Status::Disconnected };
	if(!Events::post(Facility::TCP, event)){
		ESP_LOGW(TAG, "Event pool exhausted, TCP disconnected event dropped");
	}
}

bool TCPClient::read(uint8_t* buf, size_t count){
	int fd;
	{ std::lock_guard<std::mutex> lock(fdMut); fd = sock; }
	if(fd == -1){
		ESP_LOGW(TAG, "Read, but not connected");
		return false;
	}

	if(count == 0 || buf == nullptr) return true;

	size_t total = 0;
	while(total < count){
		int now = ::read(fd, buf + total, count - total);

		if(now == 0){
			disconnect();
			return false;
		}else if(now < 0){
			if(errno == EAGAIN || errno == EWOULDBLOCK){
				fd_set fds;
				FD_ZERO(&fds);
				FD_SET(fd, &fds);
				timeval tv = { .tv_sec = 0, .tv_usec = 100000 };
				int sel = select(fd + 1, &fds, nullptr, nullptr, &tv);
				if(sel <= 0){
					disconnect();
					return false;
				}
				continue;
			}else{
				disconnect();
				return false;
			}
		}

		total += now;
	}

	return true;
}

bool TCPClient::write(uint8_t* data, size_t count){
	int fd;
	{ std::lock_guard<std::mutex> lock(fdMut); fd = sock; }
	if(fd == -1){
		ESP_LOGW(TAG, "Write, but not connected");
		return false;
	}

	if(count == 0 || data == nullptr) return true;

	size_t total = 0;
	while(total < count){
		int now = ::write(fd, data + total, count - total);

		if(now == 0){
			disconnect();
			return false;
		}else if(now < 0){
			if(errno == EAGAIN || errno == EWOULDBLOCK){
				fd_set fds;
				FD_ZERO(&fds);
				FD_SET(fd, &fds);
				timeval tv = { .tv_sec = 0, .tv_usec = 100000 };
				int sel = select(fd + 1, nullptr, &fds, nullptr, &tv);
				if(sel <= 0){
					disconnect();
					return false;
				}
				continue;
			}else{
				disconnect();
				return false;
			}
		}

		total += now;
	}

	return true;
}

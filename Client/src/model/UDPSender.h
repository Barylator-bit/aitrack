#pragma once

#include <Winsock2.h>
#include <Ws2tcpip.h>
#include <Ws2def.h>

#include <string>


/**
	Data sender to Opentrack using UDP
*/
class UDPSender
{
private:
	const int BUFFER_SIZE = sizeof(double) * 6;
	double position_data[6];

	union
	{
		sockaddr_in  dest;
		sockaddr_in6 dest_IPv6;
	};
	union
	{
		sockaddr_in  local;
		sockaddr_in6 local_IPv6;
	};

	WSAData data;
	bool wsa_started = false;
	SOCKET s = INVALID_SOCKET;
	int dest_len = 0;

public:
	std::string ip;
	int port;
	bool valid = true;
	// Last Winsock error code of a failed send (0 = none)
	int last_error = 0;

	UDPSender(const char* dest_ip, int dest_port);
	~UDPSender();

	/**
		Sends a data vector to opentrack.
		@param data: Size 6 array which contains [X,Y,Z,Yaw,Pitch,Roll].
	*/
	bool send_data(double* data);
};
#include <iostream>
#include <cstring>

#include "UDPSender.h"

// Pakiet dla OpenTracka ("UDP over network"): 6 x double = 48 bajtów,
// kolejność X, Y, Z [cm], yaw, pitch, roll [stopnie]. Format bez zmian względem oryginału.

UDPSender::UDPSender(const char* dest_ip, int dest_port)
{
    this->ip = std::string(dest_ip);
    this->port = dest_port;

    int wsa_err = WSAStartup(MAKEWORD(2, 2), &data);
    if (wsa_err != 0)
    {
        std::cout << "[UDP] WSAStartup failed: " << wsa_err << std::endl;
        this->valid = false;
        return;
    }
    wsa_started = true;

    memset(&dest_IPv6, 0, sizeof(dest_IPv6));
    memset(&local_IPv6, 0, sizeof(local_IPv6));

    if (inet_pton(AF_INET6, dest_ip, &dest_IPv6.sin6_addr) == 1)
    {
        // valid IPv6 address
        this->s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);

        dest_IPv6.sin6_family = AF_INET6;
        dest_IPv6.sin6_port = htons(dest_port);
        dest_len = sizeof(dest_IPv6);
        local_IPv6.sin6_addr = IN6ADDR_ANY_INIT;
        local_IPv6.sin6_family = AF_INET6;
        local_IPv6.sin6_port = htons(0);

        if (this->s != INVALID_SOCKET && bind(s, (sockaddr*)&local_IPv6, sizeof(local_IPv6)) == SOCKET_ERROR)
            std::cout << "[UDP] bind (IPv6) failed: " << WSAGetLastError() << std::endl;
    }
    else if (inet_pton(AF_INET, dest_ip, &dest.sin_addr) == 1)
    {
        // valid IPv4 address
        this->s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

        dest.sin_family = AF_INET;
        dest.sin_port = htons(dest_port);
        dest_len = sizeof(dest);

        local.sin_family = AF_INET;
        local.sin_port = htons(0);
        local.sin_addr.s_addr = htonl(INADDR_ANY);
        if (this->s != INVALID_SOCKET && bind(s, (sockaddr*)&local, sizeof(local)) == SOCKET_ERROR)
            std::cout << "[UDP] bind (IPv4) failed: " << WSAGetLastError() << std::endl;
    }
    else
    {
        // In case of invalid address better mark this sender as invalid
        // and not use loopback. User of this class hould know whether he/she 
        // has made a mistake.
        this->valid = false;
        std::cout << "[UDP] Invalid IP Address: " << this->ip << std::endl;
        return;
    }

    if (this->s == INVALID_SOCKET)
    {
        std::cout << "[UDP] socket() failed: " << WSAGetLastError() << std::endl;
        this->valid = false;
    }
}

UDPSender::~UDPSender()
{
    std::cout << "Closing connection" << std::endl;
    if (s != INVALID_SOCKET)
        closesocket(s);
    if (wsa_started)
        WSACleanup();
}


bool UDPSender::send_data(double* d)
{
    if (!valid || s == INVALID_SOCKET)
        return false;

    const char* pkt = (const char*)d;
    int sent = sendto(s, pkt, BUFFER_SIZE, 0, (sockaddr*)&dest, dest_len);
    if (sent != BUFFER_SIZE)
    {
        last_error = (sent == SOCKET_ERROR) ? WSAGetLastError() : -1;
        return false;
    }
    last_error = 0;
    return true;
}

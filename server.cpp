#include <iostream>
#include <WinSock2.h>
#include <thread>
#include <string>
#include <mutex>
#include <vector>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

mutex cout_mutex;

struct client{
	SOCKET sock;
	string ip;
	unsigned short port;
	int index;
};

vector<client> clients;

void broadcast(string message){
	for(int i = 0; i < clients.size(); i++){
		send(clients[i].sock, message.c_str(), message.size(), 0);
	}
}

//individually get messages
void handleClient(int index){
	SOCKET sock = clients[index].sock;
	string ip = clients[index].ip;
	unsigned short port = clients[index].port;
	char username[1024];
	int username_len = recv(sock, username, 1024, 0);
	if(username_len > 0){
		username[username_len] = '\0';
		{
			lock_guard<mutex> lock(cout_mutex);
			cout << username << " joined the server. ip: " << ip << ":" << port << '\n';
		}
	}
	else{
		{
			lock_guard<mutex> lock(cout_mutex);
			if(WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAETIMEDOUT){
				cout << ip << ":" << port << " disconnected" << '\n';
			}
			else cout << ip << ":" << port << " tried to join the server but got something wrong" << '\n';
		}
		return;
	}
	
	char buf[1024];
	while(true){
		int len = recv(sock, buf, 1024, 0);
		
		if(len > 0){
			buf[len] = '\0';
			{
				lock_guard<mutex> lock(cout_mutex);
				string str_username(username);
				string message = str_username + ":" + buf;
				cout << message << '\n';
				broadcast(message);
			}
		}
		else if(len == 0){
			{
				lock_guard<mutex> lock(cout_mutex);
				cout << username << " disconnected" << '\n';
			}
			auto it = clients.begin() + index;
			clients.erase(it);
			break;
		}
		else{
			{
				lock_guard<mutex> lock(cout_mutex);
				if(WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAETIMEDOUT){
					cout << username << " disconnected" << '\n';
				}
				else cout << "Recv error from " << username << '\n';
			}
			auto it = clients.begin() + index;
			clients.erase(it);
			break;
		}
	}
	closesocket(sock);
}

int main(){
	//initialize WSA
	WORD sockVersion = MAKEWORD(2, 2);
	WSADATA wsaData;
	
	if(WSAStartup(sockVersion, &wsaData) != 0){
		cout << "Failed to initialize wsa" << '\n';
		return 114514;
	}
	
	//generate a socket for server
	SOCKET sock_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if(sock_listen == INVALID_SOCKET){
		cout << "Failed to generate server socket" << '\n';
		return 114514;
	}
	
	//bind server socket with IP and port
	
	sockaddr_in sock_in;
	sock_in.sin_family = AF_INET;
	sock_in.sin_port = htons(8888);
	sock_in.sin_addr.S_un.S_addr = INADDR_ANY;
	
	//use bind() to value socket with an appointed value
	if(bind(sock_listen, (LPSOCKADDR) &sock_in, sizeof(sock_in)) == SOCKET_ERROR){
		cout << "Failed to bind" << '\n';
	}
	
	//start to listen
	if(listen(sock_listen, 5) == SOCKET_ERROR){
		cout << "Failed to listen" << '\n';
	}
	
	cout << "Server listening on port 8888.." << '\n';
	
	//accept loop
	while(true){
		sockaddr_in remote_addr;
		int addr_len = sizeof(remote_addr);
		SOCKET sock_client = accept(sock_listen, (LPSOCKADDR) &remote_addr, &addr_len);
		if(sock_client == INVALID_SOCKET){
			{
				lock_guard<mutex> lock(cout_mutex);
				cout << "Failed to accept" << '\n';
			}
			continue;
		}
		string client_ip = inet_ntoa(remote_addr.sin_addr);
		unsigned short client_port = ntohs(remote_addr.sin_port);
		{
			lock_guard<mutex> lock(cout_mutex);
			cout << "Client connected: " << client_ip << ":" << client_port << '\n';
		}
		
		//create a new client object
		client new_client;
		new_client.sock = sock_client;
		new_client.ip = client_ip;
		new_client.port = client_port;
		new_client.index = clients.size();
		clients.push_back(new_client);
		
		//create a thread to get messages individually
		thread t(handleClient, new_client.index);
		t.detach();
	}
	
	//close
	closesocket(sock_listen);
	WSACleanup();
	return 0;
}

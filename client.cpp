#include <iostream>
#include <WinSock2.h>
#include <cstring>
#include <thread>
#include <windows.h>
#include <conio.h>
#include <mutex>
#include <ws2tcpip.h>

#pragma comment(lib, "ws2_32.lib")

using namespace std;

mutex console_mutex;

//some fucking windows console api
void gotoxy(short x, short y){
	COORD pos = {x, y};
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	SetConsoleCursorPosition(hOut, pos);
}

short getWindowHeight(){
	CONSOLE_SCREEN_BUFFER_INFO info;
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	GetConsoleScreenBufferInfo(hOut, &info);
	return info.dwSize.Y;
}

short getWindowWidth(){
	CONSOLE_SCREEN_BUFFER_INFO info;
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	GetConsoleScreenBufferInfo(hOut, &info);
	return info.dwSize.X;
}

COORD getCursorPos(){
	CONSOLE_SCREEN_BUFFER_INFO info;
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	GetConsoleScreenBufferInfo(hOut, &info);
	return info.dwCursorPosition;
}

WORD getCursorAttribute(){
	CONSOLE_SCREEN_BUFFER_INFO info;
	HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
	GetConsoleScreenBufferInfo(hOut, &info);
	return info.wAttributes;
}

//get messages from the server
void getBroadcast(SOCKET sock_client){
	char buf[1024];
	while(true){
		int len = recv(sock_client, buf, 1024, 0);
		{
			lock_guard<mutex> lock(console_mutex);
			COORD original_cursor_pos = getCursorPos();
			HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
			char cDetect;
			int i = 0;
			for(; i < getWindowHeight(); i++){
				COORD pos = {0, (short) i};
				DWORD len;
				ReadConsoleOutputCharacter(hOut, &cDetect, 1, pos, &len);
				if(cDetect == ' ' && len == 1){
					gotoxy(0, i);
					break;
				}
			}
			if(len > 0){
				if(i == getWindowHeight()){
					//no blank, move messages up
					short line = len / getWindowWidth() + 1;
					SMALL_RECT scrollRect = {0, 0, (short) (getWindowWidth() - 1), (short) (getWindowHeight() - 2)};
					COORD dest = {0, (short) -line};
					CHAR_INFO fill;
					fill.Char.AsciiChar = ' ';
					fill.Attributes = getCursorAttribute();
					ScrollConsoleScreenBuffer(hOut, &scrollRect, NULL, dest, &fill);
					gotoxy(0, getWindowHeight() - line - 1);
				}
				buf[len] = '\0';
				cout << buf << '\n';
			}
			else{
				if(WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAETIMEDOUT){
					cout << "Disconnected to server" << '\n';
				}
				else cout << "Failed to get messages from server" << '\n';
				return;
			}
			gotoxy(original_cursor_pos.X, original_cursor_pos.Y);
		}
	}
}

//manual input
void input(char* data){
	short wHeight = getWindowHeight();
	{
		lock_guard<mutex> lock(console_mutex);
		//fill a blank line
		for(int i = 4; i < getWindowWidth(); i++){
			gotoxy(i, wHeight - 1);
			cout << ' ';
		}
		gotoxy(4, wHeight - 1);
	}

	//start to input
	string current_input = "";
	int offset = 0;
	while(true){
		char ch = _getch();
		if((ch == '\r' || ch == '\n') && !current_input.empty()){
			strcpy(data, current_input.c_str());
			break;
		}
		else if(ch == '\b' && !current_input.empty()){
			{
				lock_guard<mutex> lock(console_mutex);
				if(offset == 0){
					gotoxy(4 + current_input.length() - 1, wHeight - 1);
					cout << ' ';
					gotoxy(4 + current_input.length() - 1, wHeight - 1);	
				}
				else{
					gotoxy(4, wHeight - 1);
					for(int i = 4; i < getWindowWidth(); i++){
						cout << ' ';
					}
					gotoxy(4, wHeight - 1);
					offset--;
					cout << current_input.substr(offset, getWindowWidth() - 4 - 1);
				}
			}
			current_input.pop_back();
		}
		else if (ch >= 32 && ch <= 126){
			{
				lock_guard<mutex> lock(console_mutex);
				current_input.push_back(ch);
				if(current_input.length() > getWindowWidth() - 4) offset++;
				if(offset == 0){
					gotoxy(4 + current_input.length() - 1, wHeight - 1);
					cout << ch;
				}
				else{
					gotoxy(4, wHeight - 1);
					for(int i = 4; i < getWindowWidth(); i++){
						cout << ' ';
					}
					gotoxy(4, wHeight - 1);
					cout << current_input.substr(offset, getWindowWidth() - 4 - 1);
				}
			}
		}
	}
}

int main(){
	//initialize WSA
	WORD sockVersion = MAKEWORD(2, 2);
	WSADATA wsaData;
	
	if(WSAStartup(sockVersion, &wsaData) != 0){
		cout << "Failed to initialize wsa" << '\n';
		return 114514;
	}
	
	//generate a socket for client
	SOCKET sock_client = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	if(sock_client == INVALID_SOCKET){
		cout << "Failed to generate client socket" << '\n';
		return 114514;
	}
	
	string available_uri;
	cout << "If you need to use uri, please enter it, or enter \"pass\" to pass ";
	cin >> available_uri;
	
	//set server address and port
	sockaddr_in server_addr;
	server_addr.sin_family = AF_INET;
	server_addr.sin_port = htons(8888);
	//if use tcp://... oh something shit
	if(available_uri != "pass"){
		string hostPart = available_uri.substr(6);
		int colonPos = hostPart.find(":");
		if(colonPos == string::npos){
			cout << "Failed to analyze uri" << '\n';
			return 114514;
		}
		string host = hostPart.substr(0, colonPos);
		string postStr = hostPart.substr(colonPos + 1);
		struct addrinfo hints = {}, *result = NULL;
		hints.ai_family = AF_INET;
		hints.ai_socktype = SOCK_STREAM;
		hints.ai_protocol = IPPROTO_TCP;
		if(getaddrinfo(host.c_str(), postStr.c_str(), &hints, &result) != 0){
			cout << "Failed to analyze host" << '\n';
			return 114514;
		}
		server_addr = *(sockaddr_in*)result -> ai_addr;
	}
	else server_addr.sin_addr.S_un.S_addr = inet_addr("127.0.0.1");
	
	if(connect(sock_client, (LPSOCKADDR) &server_addr, sizeof(server_addr)) == SOCKET_ERROR){
		cout << "Failed to connect" << '\n';
		closesocket(sock_client);
		WSACleanup();
		return 114514;
	}
	
	cout << "Connected to the server" << '\n';
	
	//set a username
	bool username_succ = false;
	while(!username_succ){
		cout << "Enter your username: ";
		char username[1024];
		cin >> username;
		cin.ignore();
		int username_ret = send(sock_client, username, strlen(username), 0);
		if(username_ret == SOCKET_ERROR){
			if(WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAETIMEDOUT){
				cout << "Disconnected to server" << '\n';
			}
			else cout << "Failed to send username to server" << '\n';
			continue;
		}
		else{
			cout << "Succeeded. your username: " << username << '\n';
			break;
		}
	}
	
	thread t(getBroadcast, sock_client);
	t.detach();
	
	//send data in a loop
	char send_data[1024];
	while(true){
		{
			lock_guard<mutex> lock(console_mutex);
			gotoxy(0, getWindowHeight() - 1);
			cout << ">>> ";
		}
		input(send_data);
		int send_ret = send(sock_client, send_data, strlen(send_data), 0);
		if(send_ret == SOCKET_ERROR){
			lock_guard<mutex> lock(console_mutex);
			if(WSAGetLastError() == WSAECONNRESET || WSAGetLastError() == WSAETIMEDOUT){
				cout << "Disconnected to server" << '\n';
			}
			else cout << "Failed to send" << '\n';
		}
	}
	
	closesocket(sock_client);
	WSACleanup();
	
	return 0;
}

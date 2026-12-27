#pragma once
#include <string>
int RunMCPServer();
bool StartMCPHttpServer(unsigned short port, std::string& error);
void StopMCPHttpServer();
bool IsMCPHttpServerRunning();
bool TestMCPHttpServer(unsigned short port, std::string& result);

#pragma once

#include <functional>
#include <string>

// Native EasyHammer MCP server (Streamable HTTP + stdio).
//
// The editor registers a live tool handler so AI clients can inspect and edit
// the map currently open in the GUI and capture viewport screenshots. When no
// editor is attached (for example `EasyHammer --mcp`), entity tools fall back
// to reading/editing the VMF file supplied in the tool arguments.

int RunMCPServer();

bool StartMCPHttpServer(unsigned short port, std::string& error);
void StopMCPHttpServer();
bool IsMCPHttpServerRunning();
bool TestMCPHttpServer(unsigned short port, std::string& result);

// Tool catalog shared by the live editor and the headless file fallback.
std::string ListMCPToolsJson();

// Invoke a tool. Returns a complete MCP CallToolResult JSON object:
// {"content":[...],"isError":false}. argumentsJson must be a JSON object.
std::string CallMCPTool(const std::string& tool, const std::string& argumentsJson);

// Live editor bridge. Handler is called from the MCP HTTP/stdio thread and
// must marshal to the editor's main thread if it touches UI/map state.
// It returns a complete MCP CallToolResult JSON object.
using MCPToolHandler = std::function<std::string(const std::string& tool, const std::string& argumentsJson)>;
void SetMCPToolHandler(MCPToolHandler handler);
void ClearMCPToolHandler();

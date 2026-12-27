#include "EasyHammer/MCPServer.h"
#include "EasyHammer/VMF.h"
#include <iostream>
#include <regex>
#include <sstream>
#include <thread>
#include <atomic>
#include <mutex>
#include <cstring>
#include <filesystem>
#include <algorithm>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <windows.h>
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <arpa/inet.h>
#endif

static std::string get(const std::string& s, const char* key);
static std::string esc(const std::string& s);
namespace {
#ifdef _WIN32
using Socket = SOCKET;
constexpr Socket BadSocket = INVALID_SOCKET;
void closeSocket(Socket s) { if (s != BadSocket) closesocket(s); }
#else
using Socket = int;
constexpr Socket BadSocket = -1;
void closeSocket(Socket s) { if (s != BadSocket) close(s); }
#endif
std::atomic<bool> httpRunning{false};
std::atomic<Socket> listenSocket{BadSocket};
std::thread httpThread;

std::string jsonResponse(const std::string& id, const std::string& result) {
    return "{\"jsonrpc\":\"2.0\",\"id\":" + id + ",\"result\":" + result + "}";
}
std::string handleMCP(const std::string& body) {
    std::smatch im; std::regex idre("\\\"id\\\"\\s*:\\s*(\\d+|\\\"[^\\\"]*\\\")");
    std::string id = std::regex_search(body, im, idre) ? im[1].str() : std::string{};
    std::string method = get(body, "method"), result;
    if (method == "initialize") result = "{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"easyhammer\",\"version\":\"1.0.0\"}}";
    else if (method == "ping") result = "{}";
    else if (method == "tools/list") result = "{\"tools\":[{\"name\":\"inspect_map\",\"description\":\"Inspect entities in a VMF map\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"}},\"required\":[\"path\"]}},{\"name\":\"set_entity_property\",\"description\":\"Set a property on an existing VMF entity and save the map\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"},\"index\":{\"type\":\"integer\"},\"key\":{\"type\":\"string\"},\"value\":{\"type\":\"string\"}},\"required\":[\"path\",\"index\",\"key\",\"value\"]}},{\"name\":\"add_entity\",\"description\":\"Add a VMF entity and save the map\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"},\"classname\":{\"type\":\"string\"}},\"required\":[\"path\",\"classname\"]}}]}";
    else if (method == "tools/call") {
        try {
            std::string path=get(body,"path"), name=get(body,"name"); KVDocument doc;
            if (path.empty() || !::LoadVMF(path,doc)) throw std::runtime_error("Unable to read VMF path");
            if (name == "inspect_map") {
                int n=0; for (const auto& e:doc.root) n += e.key=="entity";
                result="{\"content\":[{\"type\":\"text\",\"text\":\"VMF loaded; entities="+std::to_string(n)+"\"}]}";
            } else if (name == "set_entity_property") {
                std::smatch m; std::regex ix("\\\"index\\\"\\s*:\\s*(\\d+)");
                if (!std::regex_search(body,m,ix)) throw std::runtime_error("index required");
                int wanted=std::stoi(m[1]), n=0; KVElement* entity=nullptr;
                for(auto& e:doc.root) if(e.key=="entity" && n++==wanted){entity=&e;break;}
                auto key=get(body,"key"), val=get(body,"value");
                if(!entity || key.empty() || key=="id" || key=="classname") throw std::runtime_error("Invalid entity or property");
                auto* p=FindChild(*entity,key); if(p)p->value=val;else AddChild(*entity,key,val);
                if(!::SaveVMF(path,doc))throw std::runtime_error("Unable to save VMF");
                result="{\"content\":[{\"type\":\"text\",\"text\":\"Property saved\"}]}";
            } else if (name == "add_entity") {
                auto classname = get(body, "classname");
                if (classname.empty()) throw std::runtime_error("classname required");
                KVElement entity("entity", {}); AddChild(entity, "id", std::to_string(1000 + doc.root.size()));
                AddChild(entity, "classname", classname); doc.root.push_back(std::move(entity));
                if (!::SaveVMF(path, doc)) throw std::runtime_error("Unable to save VMF");
                result = "{\"content\":[{\"type\":\"text\",\"text\":\"Entity added\"}]}";
            } else throw std::runtime_error("Unknown MCP tool");
        } catch(const std::exception& e) { result="{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\""+esc(e.what())+"\"}]}"; }
    } else return {};
    return id.empty()?std::string{}:jsonResponse(id,result);
}
void serve(Socket client) {
    std::string req; char buf[4096]; int n;
    while ((n=recv(client,buf,sizeof(buf),0))>0) { req.append(buf,n); auto sep=req.find("\r\n\r\n"); if(sep!=std::string::npos){ std::smatch m; std::regex lenre("[Cc]ontent-[Ll]ength:\\s*(\\d+)"); size_t len=0; if(std::regex_search(req,m,lenre))len=std::stoul(m[1]); if(req.size()>=sep+4+len)break; } }
    auto sep=req.find("\r\n\r\n"); std::string body=sep==std::string::npos?"":req.substr(sep+4);
    std::string response=handleMCP(body);
    std::string headers="HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nMCP-Protocol-Version: 2024-11-05\r\nContent-Length: "+std::to_string(response.size())+"\r\nConnection: close\r\n\r\n";
    send(client,headers.data(),static_cast<int>(headers.size()),0); if(!response.empty())send(client,response.data(),static_cast<int>(response.size()),0); closeSocket(client);
}
}

bool StartMCPHttpServer(unsigned short port, std::string& error) {
    if(httpRunning) return true;
#ifdef _WIN32
    WSADATA data; if(WSAStartup(MAKEWORD(2,2),&data)!=0){error="Winsock initialization failed";return false;}
#endif
    Socket s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP); if(s==BadSocket){error="Could not create local socket";return false;}
    int yes=1; setsockopt(s,SOL_SOCKET,SO_REUSEADDR,reinterpret_cast<const char*>(&yes),sizeof(yes));
    sockaddr_in addr{}; addr.sin_family=AF_INET; addr.sin_port=htons(port); inet_pton(AF_INET,"127.0.0.1",&addr.sin_addr);
    if(bind(s,reinterpret_cast<sockaddr*>(&addr),sizeof(addr))!=0 || listen(s,8)!=0){closeSocket(s);error="Could not bind localhost port";return false;}
    listenSocket=s; httpRunning=true;
    httpThread=std::thread([s](){while(httpRunning){Socket c=accept(s,nullptr,nullptr);if(c==BadSocket)break;serve(c);} });
    return true;
}
void StopMCPHttpServer(){if(!httpRunning.exchange(false))return;auto s=listenSocket.exchange(BadSocket);closeSocket(s);if(httpThread.joinable())httpThread.join();
#ifdef _WIN32
    WSACleanup();
#endif
}
bool IsMCPHttpServerRunning(){return httpRunning.load();}
bool TestMCPHttpServer(unsigned short port, std::string& result) {
    auto path=std::filesystem::temp_directory_path()/"easyhammer_mcp_gui_test.vmf";
    KVDocument doc; KVElement ent("entity",{}); AddChild(ent,"id","1"); AddChild(ent,"classname","info_player_start"); doc.root.push_back(std::move(ent));
    if(!::SaveVMF(path,doc)){result="Could not create temporary VMF";return false;}
    auto call=[&](const std::string& body)->std::string {
        Socket s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP); if(s==BadSocket)return {};
        sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);inet_pton(AF_INET,"127.0.0.1",&a.sin_addr);
        if(connect(s,reinterpret_cast<sockaddr*>(&a),sizeof(a))!=0){closeSocket(s);return {};}
        std::string req="POST /mcp HTTP/1.1\r\nHost: 127.0.0.1\r\nContent-Type: application/json\r\nContent-Length: "+std::to_string(body.size())+"\r\n\r\n"+body;
        send(s,req.data(),static_cast<int>(req.size()),0);std::string out;char b[2048];int n;while((n=recv(s,b,sizeof(b),0))>0)out.append(b,n);closeSocket(s);return out;
    };
    std::string p=path.string(); std::string escaped; for(char c:p){if(c=='\\'||c=='"')escaped+='\\';escaped+=c;}
    auto init=call("{\"jsonrpc\":\"2.0\",\"id\":10,\"method\":\"initialize\",\"params\":{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{},\"clientInfo\":{\"name\":\"EasyHammer test\",\"version\":\"1\"}}}");
    auto listed=call("{\"jsonrpc\":\"2.0\",\"id\":11,\"method\":\"tools/list\"}");
    auto edited=call("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"tools/call\",\"params\":{\"name\":\"set_entity_property\",\"arguments\":{\"path\":\""+escaped+"\",\"index\":0,\"key\":\"mcp_check\",\"value\":\"launcher_test\"}}}");
    auto added=call("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"add_entity\",\"arguments\":{\"path\":\""+escaped+"\",\"classname\":\"info_player_start\"}}}");
    auto read=call("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"inspect_map\",\"arguments\":{\"path\":\""+escaped+"\"}}}");
    KVDocument verify;bool ok=init.find("easyhammer")!=std::string::npos && listed.find("add_entity")!=std::string::npos && edited.find("Property saved")!=std::string::npos && added.find("Entity added")!=std::string::npos && read.find("entities=2")!=std::string::npos && ::LoadVMF(path,verify);
    if(ok){auto it=std::find_if(verify.root.begin(),verify.root.end(),[](const KVElement&e){return e.key=="entity";});auto*v=it==verify.root.end()?nullptr:FindChild(*it,"mcp_check");ok=v&&v->value=="launcher_test";}
    std::error_code ec;std::filesystem::remove(path,ec);result=ok?"Passed: MCP endpoint edited, added, and read VMF entities back.":"MCP endpoint edit/add/read verification failed";return ok;
}

static std::string get(const std::string& s, const char* key) {
    std::regex re(std::string("\\\"") + key + "\\\"\\s*:\\s*\\\"((?:\\\\.|[^\\\"])*)\\\"");
    std::smatch m; if (!std::regex_search(s, m, re)) return {};
    std::string raw=m[1].str(), value;
    for(size_t i=0;i<raw.size();++i){if(raw[i]=='\\'&&i+1<raw.size()){char c=raw[++i];value+=c=='n'?'\n':c=='r'?'\r':c=='t'?'\t':c;}else value+=raw[i];}
    return value;
}
static std::string esc(const std::string& s) {
    std::string o; for (char c : s) { if (c == '\\' || c == '"') o += '\\'; if (c == '\n') { o += "\\n"; continue; } o += c; } return o;
}
int RunMCPServer() {
#ifdef _WIN32
    auto inHandle = GetStdHandle(STD_INPUT_HANDLE), outHandle = GetStdHandle(STD_OUTPUT_HANDLE);
    if (inHandle && inHandle != INVALID_HANDLE_VALUE) _dup2(_open_osfhandle(reinterpret_cast<intptr_t>(inHandle), _O_TEXT), 0);
    if (outHandle && outHandle != INVALID_HANDLE_VALUE) _dup2(_open_osfhandle(reinterpret_cast<intptr_t>(outHandle), _O_TEXT), 1);
#endif
    std::string line;
    while (std::getline(std::cin, line)) {
        std::smatch idMatch;
        std::regex idPattern("\\\"id\\\"\\s*:\\s*(\\d+|\\\"[^\\\"]*\\\")");
        const auto id = std::regex_search(line, idMatch, idPattern) ? idMatch[1].str() : std::string{};
        const auto method = get(line, "method");
        std::string result;
        if (method == "initialize") result = "{\"protocolVersion\":\"2024-11-05\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"easyhammer\",\"version\":\"1.0.0\"}}";
        else if (method == "tools/list") result = "{\"tools\":[{\"name\":\"inspect_map\",\"description\":\"Inspect a VMF map\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"}},\"required\":[\"path\"]}},{\"name\":\"set_entity_property\",\"description\":\"Edit a VMF entity property and save the map\",\"inputSchema\":{\"type\":\"object\",\"properties\":{\"path\":{\"type\":\"string\"},\"index\":{\"type\":\"integer\"},\"key\":{\"type\":\"string\"},\"value\":{\"type\":\"string\"}},\"required\":[\"path\",\"index\",\"key\",\"value\"]}}]}";
        else if (method == "tools/call") {
            try {
                const std::string path = get(line, "path"), name = get(line, "name");
                KVDocument doc; if (path.empty() || !::LoadVMF(path, doc)) throw std::runtime_error("Unable to read VMF path");
                if (name == "inspect_map") {
                    int entities = 0, solids = 0; for (const auto& e : doc.root) { entities += e.key == "entity"; solids += e.key == "world"; }
                    result = "{\"content\":[{\"type\":\"text\",\"text\":\"VMF loaded; entities=" + std::to_string(entities) + ", world blocks=" + std::to_string(solids) + "\"}]}";
                } else if (name == "set_entity_property") {
                    const auto key = get(line, "key"), val = get(line, "value"); std::smatch m;
                    std::regex ir("\\\"index\\\"\\s*:\\s*(\\d+)"); if (!std::regex_search(line, m, ir)) throw std::runtime_error("index required");
                    int wanted = std::stoi(m[1]); int idx = 0; KVElement* target = nullptr;
                    for (auto& e : doc.root) if (e.key == "entity" && idx++ == wanted) { target = &e; break; }
                    if (!target || key.empty() || key == "id" || key == "classname") throw std::runtime_error("Invalid entity index or property key");
                    auto* prop = FindChild(*target, key); if (prop) prop->value = val; else AddChild(*target, key, val);
                    if (!::SaveVMF(path, doc)) throw std::runtime_error("Unable to save VMF");
                    result = "{\"content\":[{\"type\":\"text\",\"text\":\"Property saved\"}]}";
                } else throw std::runtime_error("Unknown tool");
            } catch (const std::exception& e) { result = "{\"isError\":true,\"content\":[{\"type\":\"text\",\"text\":\"" + esc(e.what()) + "\"}]}"; }
        } else if (method == "notifications/initialized") continue;
        else if (method == "ping") result = "{}";
        else continue;
        if (!id.empty()) std::cout << "{\"jsonrpc\":\"2.0\",\"id\":" << id << ",\"result\":" << result << "}\n" << std::flush;
    }
    return 0;
}

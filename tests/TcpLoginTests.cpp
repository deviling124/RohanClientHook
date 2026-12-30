// TcpLogin without the client.
//   TcpLoginTests.exe                                     parsing and offline checks only
//   TcpLoginTests.exe <port> <server key> <id> <password> also talks to a running rohan-login on
//                                                         127.0.0.1 with that account
#include <winsock2.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "../shared/DeviceIdProtocol.h"
#include "../src/Auth/TcpLoginClient.h"

namespace {
int failures = 0;
#define CHECK(condition) \
    do { if (!(condition)) { std::printf("%s:%d: failed: %s\n", __FILE__, __LINE__, #condition); ++failures; } } while (false)

void Parsing() {
    TcpLogin::Query q;
    // The URL and body formats of the client, with its doubled slash.
    CHECK(TcpLogin::ParseRequest("http://10.0.0.5:22600//RohanAuth/Login5.asp?nation=NV",
                                 "id=alice&passwd=a%26b+c&ver=1,0,4,905&test=0&code=0&pcode=0&extra", q));
    CHECK(TcpLogin::IsAuthUrl("http://10.0.0.5:22600//RohanAuth/Login5.asp?nation=NV"));
    CHECK(q.page && q.page->opcode == LoginTcp::OpcodeLogin);
    CHECK((q.values == std::vector<std::string>{"alice", "a&b c", "NV", "1,0,4,905", "0", "0", "0"}));

    CHECK(TcpLogin::ParseRequest("https://host/RohanAuth/ServerList5.asp?id=alice&nation=NV&test=0&ver=1", nullptr, q));
    CHECK(q.page->opcode == LoginTcp::OpcodeServerList);
    CHECK((q.values == std::vector<std::string>{"alice", "NV", "0", "1"}));

    CHECK(TcpLogin::ParseRequest("http://h/RohanAuth/loginremoveUS.asp?id=bob", "passwd=x", q));
    CHECK(q.page->opcode == LoginTcp::OpcodeLoginRemove);
    CHECK((q.values == std::vector<std::string>{"bob", "x"}));

    // Auth pages the TCP server lacks fail; URLs that are not logins are left to the client.
    CHECK(TcpLogin::IsAuthUrl("http://h/RohanAuth/auth.asp?gameToken=1"));
    CHECK(!TcpLogin::IsAuthUrl("https://sale.rohan.co.kr/consignlist.asp"));
    CHECK(!TcpLogin::IsAuthUrl("http://h/report?x=/rohanauth/"));
    CHECK(!TcpLogin::ParseRequest("http://h/RohanAuth/auth.asp?gameToken=1", "", q));
    CHECK(!TcpLogin::ParseRequest("https://sale.rohan.co.kr/consignlist.asp", "", q));
    CHECK(!TcpLogin::ParseRequest("nonsense", nullptr, q));
    CHECK(!TcpLogin::ParseRequest(nullptr, nullptr, q));

    NovaChannel::PublicKey key{};
    CHECK(TcpLogin::ParseKey(std::string(128, 'a').c_str(), key) && key[0] == 0xaa);
    CHECK(!TcpLogin::ParseKey(std::string(127, 'a').c_str(), key));
    CHECK(!TcpLogin::ParseKey(std::string(128, 'g').c_str(), key));

    const auto xml = [](const std::string& port, const std::string& extra) {
        return "<?xml version=\"1.0\"?>\n<clientinfo>\n <!-- <connection><address>old</address></connection> -->\n"
               " <connection>\n  <display>Test</display>\n  <address> 10.1.2.3 </address>\n  <port>" + port +
               "</port>\n" + extra + " </connection>\n</clientinfo>\n";
    };
    TcpLogin::Server server;
    CHECK(TcpLogin::ParseClientInfo(xml("22610", ""), server));
    CHECK(server.address == "10.1.2.3" && server.port == 22610);
    // A key in the file is not read.
    CHECK(TcpLogin::ParseClientInfo(xml("22610", "<key>" + std::string(128, 'b') + "</key>"), server));
    CHECK(server.key == NovaChannel::PublicKey{});
    CHECK(!TcpLogin::ParseClientInfo(xml("0", ""), server));
    CHECK(!TcpLogin::ParseClientInfo(xml("70000", ""), server));
    CHECK(!TcpLogin::ParseClientInfo("<clientinfo></clientinfo>", server));
}

// What the hook would put in the client's buffer.
std::string Ask(const TcpLogin::Server& server, const std::string& url, const std::string& body,
                const std::vector<std::uint8_t>& device = {}) {
    TcpLogin::Query q;
    std::string reply;
    const char* error = "not a TCP page";
    bool offline = false;
    const bool parsed = TcpLogin::ParseRequest(url.c_str(), body.c_str(), q);
    q.device = device;
    if (parsed && TcpLogin::Exchange(q, server, reply, error, offline))
        return reply;
    return std::string(offline ? "OFFLINE " : "ERROR ") + error;
}

void Live(const TcpLogin::Server& server, const std::string& id, const std::string& password) {
    // The host of the client's URL is a placeholder: only clientinfo.xml says where to connect.
    const std::string base = "http://unused/RohanAuth/";
    const std::string login = "id=" + id + "&passwd=" + password + "&ver=1,0,4,905&test=0&code=0&pcode=0";

    std::string reply = Ask(server, base + "Login5.asp?nation=NV", login);
    std::printf("login          -> %s\n", reply.c_str());
    CHECK(reply.find('|') != std::string::npos);

    // With a Unique ID (sealed 0x3F05 before the request); the server logs and records it.
    DeviceIdWire::Device device;
    device.hash[0].fill(0x5A);
    device.hash[3].fill(0xA5);
    reply = Ask(server, base + "Login5.asp?nation=NV", login, DeviceIdWire::Build(device));
    std::printf("login with id  -> %s\n", reply.c_str());
    CHECK(reply.find('|') != std::string::npos);
    // The server takes the id only before a login; elsewhere the client does not send it.
    reply = Ask(server, base + "ServerList5.asp?id=" + id + "&nation=NV&test=0&ver=1,0,4,905", "",
                DeviceIdWire::Build(device));
    CHECK(reply.find('|') != std::string::npos);

    reply = Ask(server, base + "Login5.asp?nation=NV",
                "id=" + id + "&passwd=wrong&ver=1,0,4,905&test=0&code=0&pcode=0");
    std::printf("wrong password -> %s\n", reply.c_str());
    CHECK(reply == "-2");

    reply = Ask(server, base + "ServerList5.asp?id=" + id + "&nation=NV&test=0&ver=1,0,4,905", "");
    std::printf("server list    -> %s\n", reply.c_str());
    CHECK(reply.find('|') != std::string::npos);

    reply = Ask(server, base + "sendcode3.asp", "id=" + id + "&passwd=" + password);
    std::printf("send code      -> %s\n", reply.c_str());
    CHECK(reply == "-202");

    reply = Ask(server, base + "loginremove2.asp?id=" + id, "passwd=" + password);
    std::printf("login remove   -> %s\n", reply.c_str());
    CHECK(reply.rfind("ERROR", 0) != 0);

    TcpLogin::Server other = server;
    other.key[0] ^= 1;
    reply = Ask(other, base + "Login5.asp?nation=NV", login);
    std::printf("wrong key      -> %s\n", reply.c_str());
    CHECK(reply == "ERROR bad server signature");

    other = server;
    other.port = 1;
    reply = Ask(other, base + "Login5.asp?nation=NV", login);
    std::printf("no server      -> %s\n", reply.c_str());
    CHECK(reply == "OFFLINE cannot connect to the login server");
}

// Needs no server: nothing listens, then something accepts and closes, as a port forward does.
void Offline() {
    WSADATA data{};
    CHECK(WSAStartup(MAKEWORD(2, 2), &data) == 0);
    const SOCKET listener = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    int size = sizeof address;
    CHECK(bind(listener, reinterpret_cast<sockaddr*>(&address), size) == 0);
    CHECK(getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size) == 0);
    TcpLogin::Server server{"127.0.0.1", ntohs(address.sin_port), {}};
    const char* url = "http://h/RohanAuth/sendcode3.asp";
    CHECK(Ask(server, url, "id=a&passwd=b") == "OFFLINE cannot connect to the login server");
    CHECK(listen(listener, 1) == 0);
    std::thread closer([listener] { closesocket(accept(listener, nullptr, nullptr)); });
    CHECK(Ask(server, url, "id=a&passwd=b") == "OFFLINE no channel reply from the login server");
    closer.join();
    closesocket(listener);
    WSACleanup();
}
} // namespace

int main(int argc, char** argv) {
    Parsing();
    Offline();
    if (argc == 5) {
        TcpLogin::Server server{"127.0.0.1", static_cast<std::uint16_t>(std::atoi(argv[1])), {}};
        CHECK(TcpLogin::ParseKey(argv[2], server.key));
        Live(server, argv[3], argv[4]);
    }
    std::printf("%s, %d failed check(s)\n", failures ? "FAILED" : "ok", failures);
    return failures ? 1 : 0;
}

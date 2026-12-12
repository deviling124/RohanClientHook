#pragma once

// The login server's public key, built into the DLL so clientinfo.xml cannot choose it: the 128 hex
// digits of the server_key line printed by `rohan-login --genkey`. A new server key means a new DLL.
// While this is empty, a client with a clientinfo.xml cannot log in.
namespace TcpLogin {
inline constexpr char LoginServerKey[] =
    "be1206530000487fad3cbe14a95b7fa570dba9b73e2fc2174fe22a59c0be0ce8655d5bd8149c30d6a68178a908741fad6683a20da474ade18d215411e2bdaa0a";
}

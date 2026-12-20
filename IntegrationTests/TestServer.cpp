#include "Network.h"
#include "TestServer.h"
#include <stdio.h>
#include <string.h>

static const int WORKER_THREADS = 4;

/* Ceka da server otvori port ili da se proces zavrsi. */
static bool waitUntilReady(const TestServer* server) {
    for (int i = 0; i < 50; ++i) {
        SOCKET probe = connectToServer("127.0.0.1", server->port);
        if (probe != INVALID_SOCKET) {
            closeSocketSafe(&probe);
            /* Port moze da drzi i neki drugi proces; nas server se tada odmah gasi. */
            return WaitForSingleObject(server->process, 100) == WAIT_TIMEOUT;
        }
        if (WaitForSingleObject(server->process, 100) != WAIT_TIMEOUT) return false;
    }
    return false;
}

bool TestServer_Start(TestServer* server, unsigned short port, int firstCloseS, int intervalS) {
    char path[MAX_PATH];
    const DWORD length = GetModuleFileNameA(0, path, MAX_PATH);
    char* name = length > 0 && length < MAX_PATH ? strrchr(path, '\\') : 0;
    if (!name) return false;
    name[1] = '\0';
    char commandLine[MAX_PATH + 64];
    sprintf_s(commandLine, "\"%sExchangeServer.exe\" %u %d %d %d", path, port, WORKER_THREADS, firstCloseS, intervalS);

    /* Server nasledjuje samo svoj kraj pipe-a i NUL umesto konzole. */
    SECURITY_ATTRIBUTES inheritable = { sizeof(inheritable), 0, TRUE };
    HANDLE serverInput = 0;
    server->process = 0;
    server->input = 0;
    server->port = port;
    if (!CreatePipe(&serverInput, &server->input, &inheritable, 0)) return false;
    SetHandleInformation(server->input, HANDLE_FLAG_INHERIT, 0);
    HANDLE nul = CreateFileA("NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &inheritable, OPEN_EXISTING, 0, 0);

    STARTUPINFOA startup = {};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = serverInput;
    startup.hStdOutput = nul;
    startup.hStdError = nul;
    PROCESS_INFORMATION process = {};
    const bool created = CreateProcessA(0, commandLine, 0, 0, TRUE, 0, 0, 0, &startup, &process) != 0;
    CloseHandle(serverInput);
    if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
    if (!created) {
        CloseHandle(server->input);
        return false;
    }
    CloseHandle(process.hThread);
    server->process = process.hProcess;
    if (waitUntilReady(server)) return true;
    TestServer_Stop(server);
    return false;
}

bool TestServer_Stop(TestServer* server) {
    DWORD written = 0;
    DWORD exitCode = 1;
    WriteFile(server->input, "exit\n", 5, &written, 0);
    const bool finished = WaitForSingleObject(server->process, 5000) == WAIT_OBJECT_0;
    if (finished) GetExitCodeProcess(server->process, &exitCode);
    else TerminateProcess(server->process, 1); /* samo da neuspesan test ne ostavi server da radi */
    CloseHandle(server->input);
    CloseHandle(server->process);
    return finished && exitCode == 0;
}

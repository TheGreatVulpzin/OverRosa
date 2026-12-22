/* RosaAvatarLab.exe: the launcher of Rosa Avatar Lab. It finds tools/spring_lab/lab.py above its own folder and starts it with pythonw.exe, so a double
 * click opens the tool with no console window. All arguments go to lab.py. With no argument, the tool asks for a model folder.
 * The program is a launcher only. It holds no tool code, so the Python files stay the one copy of the tool. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

/* The command line after the name of this program. */
static const wchar_t *skip_program(const wchar_t *line)
{
    if (*line == L'"') {
        for (line++; *line && *line != L'"'; line++) {
        }
        if (*line) {
            line++;
        }
    } else {
        while (*line && *line != L' ') {
            line++;
        }
    }
    while (*line == L' ') {
        line++;
    }
    return line;
}

static int find_root(wchar_t *root, size_t size)
{
    wchar_t path[MAX_PATH];
    int level;
    if (!GetModuleFileNameW(NULL, path, MAX_PATH)) {
        return 0;
    }
    for (level = 0; level < 6; level++) {
        wchar_t *slash = wcsrchr(path, L'\\');
        wchar_t probe[MAX_PATH + 40];
        if (!slash) {
            return 0;
        }
        *slash = 0;
        swprintf(probe, MAX_PATH + 40, L"%ls\\tools\\spring_lab\\lab.py", path);
        if (GetFileAttributesW(probe) != INVALID_FILE_ATTRIBUTES) {
            wcsncpy(root, path, size - 1);
            root[size - 1] = 0;
            return 1;
        }
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR cmd, int show)
{
    wchar_t root[MAX_PATH];
    wchar_t line[4096];
    const wchar_t *programs[2] = {L"pythonw.exe", L"pyw.exe -3"};
    const wchar_t *args = skip_program(GetCommandLineW());
    int i;
    (void)inst;
    (void)prev;
    (void)cmd;
    (void)show;
    if (!find_root(root, MAX_PATH)) {
        MessageBoxW(NULL, L"RosaAvatarLab.exe cannot find tools\\spring_lab\\lab.py. Keep RosaAvatarLab.exe inside the OverRosa folder.", L"Rosa Avatar Lab", MB_ICONERROR);
        return 1;
    }
    for (i = 0; i < 2; i++) {
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof si);
        si.cb = sizeof si;
        swprintf(line, 4096, L"%ls -P \"%ls\\tools\\spring_lab\\lab.py\" %ls", programs[i], root, args);
        if (CreateProcessW(NULL, line, NULL, NULL, FALSE, 0, NULL, root, &si, &pi)) {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
            return 0;
        }
    }
    MessageBoxW(NULL, L"RosaAvatarLab.exe cannot start Python. Install Python 3.11 or newer and put it on the PATH.", L"Rosa Avatar Lab", MB_ICONERROR);
    return 1;
}

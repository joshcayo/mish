#ifdef _WIN32

#include "platform.h"
#include <shobjidl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <windows.h>
#include <SFML/Graphics.hpp>
#include <iostream>

std::string executableDir() {
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return "";
    std::string p(buf, n);
    size_t slash = p.find_last_of("\\/");
    return slash == std::string::npos ? std::string() : p.substr(0, slash);
}

bool loadAppIcon(sf::Image& icon) {
    // 1. Force the Taskbar and Alt-Tab switcher to use your native .ico (IDI_ICON = 1)
    // GetActiveWindow() gets the HWND of our newly spawned SFML window
    HWND hwnd = GetActiveWindow();
    if (hwnd) {
        HICON hIconBig = (HICON)LoadImage(GetModuleHandle(NULL), MAKEINTRESOURCE(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE);
        HICON hIconSmall = (HICON)LoadImage(GetModuleHandle(NULL), MAKEINTRESOURCE(1), IMAGE_ICON, 16, 16, 0);

        if (hIconBig) {
            SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIconBig);
        }
        if (hIconSmall) {
            SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIconSmall);
        }
    }

    // 2. Load the PNG resource (ID: 101) for SFML's decoration
    HRSRC hRes = FindResource(NULL, MAKEINTRESOURCE(101), RT_RCDATA);
    if (!hRes) return false;

    HGLOBAL hGlob = LoadResource(NULL, hRes);
    if (!hGlob) return false;

    DWORD size = SizeofResource(NULL, hRes);
    const void* data = LockResource(hGlob);

    if (data && size > 0) {
        return icon.loadFromMemory(data, size);
    }

    return false;
}


std::string openFolderDialog()
{
    std::string result;

    IFileDialog* dialog = nullptr;

    HRESULT hr = CoCreateInstance(
        CLSID_FileOpenDialog,
        NULL,
        CLSCTX_ALL,
        IID_PPV_ARGS(&dialog)
    );


    if (SUCCEEDED(hr))
    {
        DWORD options;

        dialog->GetOptions(&options);

        dialog->SetOptions(
            options | FOS_PICKFOLDERS
        );


        if (SUCCEEDED(dialog->Show(NULL)))
        {
            IShellItem* item;

            if (SUCCEEDED(dialog->GetResult(&item)))
            {
                PWSTR path;

                item->GetDisplayName(
                    SIGDN_FILESYSPATH,
                    &path
                );


                char buffer[MAX_PATH];

                WideCharToMultiByte(
                    CP_UTF8,
                    0,
                    path,
                    -1,
                    buffer,
                    MAX_PATH,
                    nullptr,
                    nullptr
                );


                result = buffer;

                CoTaskMemFree(path);
                item->Release();
            }
        }


        dialog->Release();
    }


    return result;
}

static std::wstring widenAscii(const std::string& s)
{
    return std::wstring(s.begin(), s.end());
}

std::string openFileDialog(const std::vector<std::string>& extensions)
{
    std::wstring filter;
    if (!extensions.empty()) {
        std::wstring label = L"Supported files (";
        std::wstring patterns;
        for (size_t i = 0; i < extensions.size(); ++i) {
            std::wstring ext = widenAscii(extensions[i]);
            if (i) { label += L"; "; patterns += L";"; }
            label += L"*." + ext;
            patterns += L"*." + ext;
        }
        label += L")";
        filter += label;
        filter.push_back(L'\0');
        filter += patterns;
        filter.push_back(L'\0');
    }
    filter += L"All files (*.*)";
    filter.push_back(L'\0');
    filter += L"*.*";
    filter.push_back(L'\0');
    filter.push_back(L'\0');

    wchar_t file[MAX_PATH] = L"";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFilter = filter.c_str();
    ofn.lpstrFile = file;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;

    if (!GetOpenFileNameW(&ofn)) return "";

    char buffer[MAX_PATH * 2];
    WideCharToMultiByte(CP_UTF8, 0, file, -1, buffer, sizeof(buffer), nullptr, nullptr);
    return std::string(buffer);
}

void openUrl(const std::string& url)
{
    ShellExecuteA(nullptr, "open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
#endif

#ifndef _WIN32
#ifndef __APPLE__

#include "platform.h"
#include <SFML/Graphics.hpp>
#include <iostream>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <limits.h>


std::string executableDir()
{
    char buf[PATH_MAX];
    ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
    if (n <= 0) return "";
    buf[n] = '\0';
    std::string p(buf);
    size_t slash = p.find_last_of('/');
    return slash == std::string::npos ? std::string() : p.substr(0, slash);
}


bool loadAppIcon(sf::Image& icon)
{
    if(icon.loadFromFile("../assets/mishicon.png"))
    {
        return true;
    }

    std::cerr << "Failed to load MISH icon\n";
    return false;
}



std::string openFolderDialog()
{
    std::string result;


    FILE* pipe = popen(
        "zenity --file-selection --directory",
        "r"
    );


    if(!pipe)
    {
        return "";
    }


    char buffer[512];

    if(fgets(buffer, sizeof(buffer), pipe))
    {
        result = buffer;


        if(!result.empty() && result.back() == '\n')
        {
            result.pop_back();
        }
    }


    pclose(pipe);

    return result;
}

std::string openFileDialog(const std::vector<std::string>& extensions)
{
    std::string filter;
    for (size_t i = 0; i < extensions.size(); ++i) {
        // Only allow safe characters in the zenity filter.
        std::string ext;
        for (char c : extensions[i]) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                (c >= '0' && c <= '9')) ext.push_back(c);
        }
        if (ext.empty()) continue;
        if (!filter.empty()) filter += " ";
        filter += "*." + ext;
    }

    std::string cmd = "zenity --file-selection";
    if (!filter.empty()) cmd += " --file-filter='Supported files | " + filter + "'";
    cmd += " 2>/dev/null";

    std::string result;
    FILE* pipe = popen(cmd.c_str(), "r");
    if (!pipe) return "";
    char buffer[1024];
    if (fgets(buffer, sizeof(buffer), pipe)) {
        result = buffer;
        while (!result.empty() && (result.back() == '\n' || result.back() == '\r')) result.pop_back();
    }
    pclose(pipe);
    return result;
}

void openUrl(const std::string& url)
{
    std::string escaped;
    for (char c : url) {
        if (c == '\'') escaped += "'\\''";
        else escaped.push_back(c);
    }
    std::string cmd = "xdg-open '" + escaped + "' >/dev/null 2>&1 &";
    int rc = std::system(cmd.c_str());
    (void)rc;
}

#endif
#endif

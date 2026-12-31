#ifdef __APPLE__

#include "platform.h"

#import <Cocoa/Cocoa.h>
#include <mach-o/dyld.h>
#include <cstdint>
#include <vector>

std::string executableDir()
{
    uint32_t size = 0;
    _NSGetExecutablePath(NULL, &size);
    if (size == 0) return "";
    std::vector<char> buf(size + 1, 0);
    if (_NSGetExecutablePath(buf.data(), &size) != 0) return "";
    std::string p(buf.data());
    size_t slash = p.find_last_of('/');
    return slash == std::string::npos ? std::string() : p.substr(0, slash);
}


std::string openFolderDialog()
{
    NSOpenPanel* panel =
        [NSOpenPanel openPanel];


    [panel setCanChooseDirectories:YES];
    [panel setCanChooseFiles:NO];


    if ([panel runModal] == NSModalResponseOK)
    {
        NSURL* url =
            [[panel URLs] firstObject];

        return std::string(
            [[url path] UTF8String]
        );
    }


    return "";
}

std::string openFileDialog(const std::vector<std::string>& extensions)
{
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    [panel setCanChooseDirectories:NO];
    [panel setCanChooseFiles:YES];
    [panel setAllowsMultipleSelection:NO];

    if (!extensions.empty()) {
        NSMutableArray* types = [NSMutableArray array];
        for (const std::string& ext : extensions) {
            [types addObject:[NSString stringWithUTF8String:ext.c_str()]];
        }
        [panel setAllowedFileTypes:types];
    }

    if ([panel runModal] == NSModalResponseOK) {
        NSURL* url = [[panel URLs] firstObject];
        if (url) return std::string([[url path] UTF8String]);
    }
    return "";
}

void openUrl(const std::string& url)
{
    NSString* s = [NSString stringWithUTF8String:url.c_str()];
    NSURL* u = [NSURL URLWithString:s];
    if (u) [[NSWorkspace sharedWorkspace] openURL:u];
}


bool loadAppIcon(sf::Image&)
{
    return false;
}


#endif

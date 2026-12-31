#pragma once

#include <string>
#include <vector>
#include <SFML/Graphics.hpp>

// Native folder picker. Returns "" when cancelled.
std::string openFolderDialog();

// Native file picker filtered by lowercase extensions without dot (e.g. {"lrc","txt"}).
// Empty list = all files. Returns "" when cancelled.
std::string openFileDialog(const std::vector<std::string>& extensions);

// Opens an http(s) link in the default browser.
void openUrl(const std::string& url);

bool loadAppIcon(sf::Image& icon);

// Folder that contains the running executable (empty when unknown).
std::string executableDir();

#pragma once
// "package ..." in the console (console_package.cpp has the list of commands).

#include <functional>
#include <string>
#include <vector>

namespace devibe::app {

class Editor;

// kind: 0 output, 2 error (as Console::print).
using ConsolePrint = std::function<void(const std::string& text, int kind)>;

// handled stays false when the line is not a package command.
bool runPackageCommand(Editor& editor, const std::vector<std::string>& args, bool& handled, const ConsolePrint& print);

}  // namespace devibe::app

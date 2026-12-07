#pragma once

#include "imgui.h"
#include "vars.h"
#include <string>

class Logger;

// Variables window: tracks everything in the VarStore — user assignments
// (a = 1+2) and generated ones (the 'ans' variable written by each
// evaluation). Click a row to edit its value (an expression is allowed,
// other variables can be referenced); every change is echoed to Logs.
class VariablesWindow
{
public:
    void draw(VarStore &store, Logger &logger, bool *p_open);

private:
    std::string editName_;
    char editBuf_[256] = "";
};
